// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_media_player.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/tabs/loft_spaces.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_icons.h"
#include "components/global_media_controls/public/format_duration.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/media_session.h"
#include "content/public/browser/media_session_service.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "services/media_session/public/cpp/media_metadata.h"
#include "services/media_session/public/cpp/media_position.h"
#include "services/media_session/public/mojom/audio_focus.mojom.h"
#include "services/media_session/public/mojom/media_session.mojom.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/render_text.h"
#include "ui/gfx/text_utils.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/animation_delegate_views.h"
#include "ui/views/controls/label.h"
#include "ui/views/view.h"

namespace loft {

namespace {

using media_session::mojom::MediaSessionAction;
using SuspendType = media_session::mojom::MediaSession::SuspendType;

constexpr int kRowHeight = 38;
constexpr int kDetailsHeight = 72;
constexpr int kBottomMargin = 6;
constexpr int kPadding = 12;
constexpr int kButtonSize = 26;
constexpr int kIconSize = 16;
constexpr int kProgressY = 54;
// There's only room for one button in a sidebar that's less wide.
constexpr int kMinRowWidth = 80;

class MediaPlayer : public views::View,
                    public views::AnimationDelegateViews,
                    public TabStripModelObserver,
                    public content::WebContentsObserver,
                    public media_session::mojom::AudioFocusObserver,
                    public media_session::mojom::MediaSessionObserver {
  METADATA_HEADER(MediaPlayer, views::View)

 public:
  MediaPlayer(BrowserWindowInterface* browser,
              const WindowSpaces* spaces,
              base::RepeatingCallback<SkColor()> get_ink)
      : views::AnimationDelegateViews(this),
        browser_(browser),
        spaces_(spaces),
        get_ink_(std::move(get_ink)) {
    SetVisible(false);
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    GetViewAccessibility().SetRole(ax::mojom::Role::kGroup);
    GetViewAccessibility().SetName(u"Media player");
    appearance_.SetSlideDuration(base::Milliseconds(220));
    expansion_.SetSlideDuration(base::Milliseconds(180));

    browser_->GetTabStripModel()->AddObserver(this);
    content::GetMediaSessionService().BindAudioFocusManager(
        audio_focus_.BindNewPipeAndPassReceiver());
    audio_focus_->AddSourceObserver(
        content::MediaSession::GetSourceId(browser_->GetProfile()),
        focus_receiver_.BindNewPipeAndPassRemote());
  }
  ~MediaPlayer() override = default;

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    const float height = kRowHeight + kBottomMargin +
                         kDetailsHeight * expansion_.GetCurrentValue();
    return gfx::Size(1, std::lround(height * appearance_.GetCurrentValue()));
  }

  void OnPaint(gfx::Canvas* canvas) override {
    views::View::OnPaint(canvas);
    const SkColor ink = get_ink_.Run();
    const Backdrop* const backdrop = spaces_->GetBackdrop();
    PaintCard(
        canvas, gfx::RectF(GetCardBounds()),
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius),
        {.color = backdrop ? backdrop->GetCardColor() : SkColorSetA(ink, 0x0F),
         .light = 0.6f,
         .darkness = GetDarkness(backdrop, ink)});

    PaintButton(canvas, ink, Item::kPlay, IsPlaying() ? "pause" : "play");
    if (width() < kMinRowWidth || !web_contents()) {
      return;
    }
    PaintButton(canvas, ink, Item::kPrevious, "skip-previous");
    PaintButton(canvas, ink, Item::kNext, "skip-next");
    PaintButton(canvas, ink, Item::kMute,
                IsMuted() ? "volume-cross" : "volume-loud");
    if (expansion_.GetCurrentValue() > 0.0) {
      PaintDetails(canvas, SkColorSetA(ink, SkColorGetA(ink) *
                                                expansion_.GetCurrentValue()));
    }
  }

  void OnMouseEntered(const ui::MouseEvent& event) override {
    if (width() >= kMinRowWidth) {
      expansion_.Show();
      StartTitle();
      UpdateTimer();
    }
  }
  void OnMouseMoved(const ui::MouseEvent& event) override {
    SetHoveredItem(GetItemAt(event.location()));
  }
  void OnMouseExited(const ui::MouseEvent& event) override {
    SetHoveredItem(Item::kNone);
    expansion_.Hide();
    UpdateTimer();
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    const Item item = GetItemAt(event.location());
    if (!event.IsOnlyLeftMouseButton() || !web_contents()) {
      return true;
    }
    if (item == Item::kProgress) {
      DragProgress(event);
    } else if (IsEnabled(item)) {
      Press(item);
    }
    return true;
  }
  bool OnMouseDragged(const ui::MouseEvent& event) override {
    if (dragged_position_) {
      DragProgress(event);
    }
    return true;
  }
  void OnMouseReleased(const ui::MouseEvent& event) override {
    if (dragged_position_ && web_contents()) {
      GetSession()->SeekTo(*dragged_position_);
    }
    OnMouseCaptureLost();
  }
  void OnMouseCaptureLost() override {
    dragged_position_.reset();
    SchedulePaint();
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    const Item item = GetItemAt(event.location());
    return item == Item::kTitle || item == Item::kProgress
               ? ui::mojom::CursorType::kHand
               : ui::Cursor();
  }

  std::u16string GetRenderedTooltipText(const gfx::Point& p) const override {
    switch (GetItemAt(p)) {
      case Item::kPrevious:
        return u"Previous";
      case Item::kPlay:
        return width() < kMinRowWidth ? metadata_.title
               : IsPlaying()          ? u"Pause"
                                      : u"Play";
      case Item::kNext:
        return u"Next";
      case Item::kMute:
        return IsMuted() ? u"Unmute" : u"Mute";
      case Item::kPictureInPicture:
        return u"Picture in picture";
      case Item::kStop:
        return u"Stop";
      case Item::kTitle:
        return metadata_.title;
      case Item::kProgress:
      case Item::kNone:
        return std::u16string();
    }
  }

  // views::AnimationDelegateViews:
  void AnimationProgressed(const gfx::Animation* animation) override {
    PreferredSizeChanged();
    SchedulePaint();
  }
  void AnimationEnded(const gfx::Animation* animation) override {
    AnimationProgressed(animation);
    if (!appearance_.IsShowing()) {
      SetVisible(false);
    }
  }

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override {
    if (selection.active_tab_changed() ||
        change.type() == TabStripModelChange::kRemoved) {
      Update();
    }
  }

  // content::WebContentsObserver:
  void WebContentsDestroyed() override {
    Track(nullptr);
    Update();
  }

  // media_session::mojom::AudioFocusObserver:
  void OnFocusGained(
      media_session::mojom::AudioFocusRequestStatePtr state) override {
    content::WebContents* const contents =
        state->request_id ? content::MediaSession::GetWebContentsFromRequestId(
                                *state->request_id)
                          : nullptr;
    if (contents && GetIndex(contents) != TabStripModel::kNoTab) {
      latest_ = contents->GetWeakPtr();
      Update();
    }
  }
  void OnFocusLost(
      media_session::mojom::AudioFocusRequestStatePtr state) override {}
  void OnRequestIdReleased(const base::UnguessableToken& request_id) override {}

  // media_session::mojom::MediaSessionObserver:
  void MediaSessionInfoChanged(
      media_session::mojom::MediaSessionInfoPtr info) override {
    info_ = std::move(info);
    Update();
  }
  void MediaSessionMetadataChanged(
      const std::optional<media_session::MediaMetadata>& metadata) override {
    metadata_ = metadata.value_or(media_session::MediaMetadata());
    StartTitle();
    UpdateTimer();
    SchedulePaint();
  }
  void MediaSessionActionsChanged(
      const std::vector<MediaSessionAction>& actions) override {
    actions_ = actions;
    SchedulePaint();
  }
  void MediaSessionImagesChanged(
      const base::flat_map<media_session::mojom::MediaSessionImageType,
                           std::vector<media_session::MediaImage>>& images)
      override {}
  void MediaSessionPositionChanged(
      const std::optional<media_session::MediaPosition>& position) override {
    position_ = position;
    SchedulePaint();
  }

 private:
  enum class Item {
    kNone,
    // In the row that's always there.
    kPrevious,
    kPlay,
    kNext,
    kMute,
    // Above it.
    kTitle,
    kPictureInPicture,
    kStop,
    kProgress,
    kMaxValue = kProgress
  };

  static bool IsPlaying(const media_session::mojom::MediaSessionInfo& info) {
    return info.is_controllable &&
           info.playback_state ==
               media_session::mojom::MediaPlaybackState::kPlaying;
  }
  bool IsPlaying() const { return info_ && IsPlaying(*info_); }
  bool IsMuted() const { return info_ && info_->muted; }

  content::MediaSession* GetSession() const {
    return content::MediaSession::Get(web_contents());
  }

  // Returns the index of a tab in this window, or kNoTab.
  int GetIndex(const content::WebContents* contents) const {
    return browser_->GetTabStripModel()->GetIndexOfWebContents(contents);
  }

  // Follows what's playing in `contents` from now on.
  void Track(content::WebContents* contents) {
    session_receiver_.reset();
    info_.reset();
    position_.reset();
    actions_.clear();
    Observe(contents);
    if (contents) {
      GetSession()->AddObserver(session_receiver_.BindNewPipeAndPassRemote());
    }
  }

  bool IsInBackground(const content::WebContents* contents) const {
    const int index =
        contents ? GetIndex(contents) : static_cast<int>(TabStripModel::kNoTab);
    return index != TabStripModel::kNoTab &&
           !browser_->GetTabStripModel()->IsTabInForeground(index);
  }

  bool IsPlayingInBackground(content::WebContents* contents) const {
    content::MediaSession* const session =
        contents ? content::MediaSession::GetIfExists(contents) : nullptr;
    // Finding the tab takes longest if there are many, so it comes last.
    return session && IsPlaying(*session->GetMediaSessionInfoSync()) &&
           IsInBackground(contents);
  }

  // Returns what this should be there for, or null.
  content::WebContents* FindMedia() const {
    if (IsPlayingInBackground(latest_.get())) {
      return latest_.get();
    }
    // It stays when it's paused, to be able to go on.
    if (IsInBackground(web_contents()) &&
        (!info_ || IsPlaying() ||
         (info_->is_controllable && appearance_.IsShowing()))) {
      return web_contents();
    }
    for (const tabs::TabInterface* tab : *browser_->GetTabStripModel()) {
      if (IsPlayingInBackground(tab->GetContents())) {
        return tab->GetContents();
      }
    }
    return nullptr;
  }

  // Shows or hides this.
  void Update() {
    content::WebContents* const media = FindMedia();
    if (media && media != web_contents()) {
      // Continues here once its state is known.
      Track(media);
      return;
    }

    if (media && info_) {
      SetVisible(true);
      appearance_.Show();
    } else if (!media) {
      appearance_.Hide();
    }
    UpdateTimer();
    SchedulePaint();
  }

  void UpdateTimer() {
    // Nothing moves unless the pointer is here.
    const bool is_scrolling = GetTitleOverflow() > 0;
    if (!expansion_.IsShowing() || !appearance_.IsShowing() ||
        !(IsPlaying() || is_scrolling)) {
      timer_.Stop();
      return;
    }
    const base::TimeDelta interval =
        base::Milliseconds(is_scrolling ? 33 : 500);
    if (!timer_.IsRunning() || timer_.GetCurrentDelay() != interval) {
      timer_.Start(FROM_HERE, interval, this, &MediaPlayer::Animate);
    }
  }
  void Animate() { SchedulePaint(); }

  // How much of the title doesn't fit.
  int GetTitleOverflow() const {
    const int title_width =
        gfx::GetStringWidth(metadata_.title, GetTitleFontList());
    return std::max(0, title_width - GetItemBounds(Item::kTitle).width());
  }

  void StartTitle() {
    title_start_ = base::TimeTicks::Now() + base::Seconds(1);
  }

  // Long titles go back and forth, with a break at both ends.
  int GetTitleOffset() const {
    constexpr float kBreak = 1.5f;
    constexpr float kSpeed = 30.0f;
    const int overflow = GetTitleOverflow();
    const float way = overflow / kSpeed;
    const float time =
        std::fmod((base::TimeTicks::Now() - title_start_).InSecondsF(),
                  2.0f * (way + kBreak));
    // There, a break, back, and another break.
    const float distance =
        time < way + kBreak ? time : 2.0f * way + kBreak - time;
    return std::clamp<int>(std::lround(distance * kSpeed), 0, overflow);
  }

  void Press(Item item) {
    content::MediaSession* const session = GetSession();
    switch (item) {
      case Item::kPrevious:
        session->PreviousTrack();
        break;
      case Item::kPlay:
        if (IsPlaying()) {
          session->Suspend(SuspendType::kUI);
        } else {
          session->Resume(SuspendType::kUI);
        }
        break;
      case Item::kNext:
        session->NextTrack();
        break;
      case Item::kMute:
        // Muting the tab would take away the other buttons.
        session->SetMute(!IsMuted());
        break;
      case Item::kTitle:
        browser_->GetTabStripModel()->ActivateTabAt(GetIndex(web_contents()));
        break;
      case Item::kPictureInPicture:
        if (info_->picture_in_picture_state ==
            media_session::mojom::MediaPictureInPictureState::
                kInPictureInPicture) {
          session->ExitPictureInPicture();
        } else {
          session->EnterPictureInPicture();
        }
        break;
      case Item::kStop:
        session->Stop(SuspendType::kUI);
        break;
      case Item::kProgress:
      case Item::kNone:
        break;
    }
  }

  bool IsEnabled(Item item) const {
    switch (item) {
      case Item::kPrevious:
        return std::ranges::contains(actions_,
                                     MediaSessionAction::kPreviousTrack);
      case Item::kNext:
        return std::ranges::contains(actions_, MediaSessionAction::kNextTrack);
      case Item::kMute:
        // Only works on a single player.
        return info_ && info_->audio_video_states &&
               info_->audio_video_states->size() == 1;
      case Item::kPictureInPicture:
        return std::ranges::contains(
                   actions_, MediaSessionAction::kEnterPictureInPicture) ||
               std::ranges::contains(actions_,
                                     MediaSessionAction::kExitPictureInPicture);
      default:
        return true;
    }
  }

  // Live streams have no end.
  bool HasDuration() const {
    return position_ && position_->duration().is_positive() &&
           !position_->duration().is_max();
  }

  std::u16string GetDurationText() const {
    return global_media_controls::GetFormattedDuration(position_->duration());
  }

  static const gfx::FontList& GetFontList() {
    return views::Label::GetDefaultFontList();
  }
  static gfx::FontList GetTitleFontList() {
    return GetFontList().DeriveWithWeight(gfx::Font::Weight::MEDIUM);
  }
  static gfx::FontList GetSmallFontList() {
    return GetFontList().DeriveWithSizeDelta(-2);
  }

  gfx::Rect GetCardBounds() const {
    gfx::Rect bounds = GetLocalBounds();
    bounds.Inset(gfx::Insets::TLBR(
        0,
        GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding),
        kBottomMargin,
        GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding)));
    return bounds;
  }

  // Everything keeps its distance to the bottom while this grows.
  gfx::Rect GetItemBounds(Item item) const {
    const gfx::Rect card = GetCardBounds();
    const gfx::Rect row(card.x(), card.bottom() - kRowHeight, card.width(),
                        kRowHeight);
    const gfx::Rect details(card.x(), row.y() - kDetailsHeight, card.width(),
                            kDetailsHeight);
    const bool is_wide = width() >= kMinRowWidth;
    const auto button_at = [](int center_x, int center_y) {
      return gfx::Rect(center_x - kButtonSize / 2, center_y - kButtonSize / 2,
                       kButtonSize, kButtonSize);
    };
    const auto button_in_row = [&](int position) {
      const int center_x =
          row.x() +
          (is_wide ? row.width() * (2 * position + 1) / 8 : row.width() / 2);
      return button_at(center_x, row.CenterPoint().y());
    };

    switch (item) {
      case Item::kPrevious:
        return is_wide ? button_in_row(0) : gfx::Rect();
      case Item::kPlay:
        return button_in_row(1);
      case Item::kNext:
        return is_wide ? button_in_row(2) : gfx::Rect();
      case Item::kMute:
        return is_wide ? button_in_row(3) : gfx::Rect();
      case Item::kStop:
        return button_at(details.right() - 20, details.y() + 20);
      case Item::kPictureInPicture:
        return button_at(details.right() - 20 - kButtonSize, details.y() + 20);
      case Item::kTitle: {
        const int end = GetItemBounds(IsEnabled(Item::kPictureInPicture)
                                          ? Item::kPictureInPicture
                                          : Item::kStop)
                            .x();
        const int left = details.x() + kPadding;
        return gfx::Rect(left, details.y() + 8, std::max(0, end - left), 36);
      }
      case Item::kProgress: {
        if (!HasDuration()) {
          return gfx::Rect();
        }
        // The times at both ends take the same room.
        const int time_width =
            gfx::GetStringWidth(GetDurationText(), GetSmallFontList()) + 8;
        gfx::Rect bounds = details;
        bounds.Inset(gfx::Insets::VH(0, kPadding + time_width));
        bounds.set_y(details.y() + kProgressY - 7);
        bounds.set_height(14);
        return bounds;
      }
      case Item::kNone:
        return gfx::Rect();
    }
  }

  Item GetItemAt(const gfx::Point& point) const {
    const gfx::Point mirrored(GetMirroredXInView(point.x()), point.y());
    for (int i = 1; i <= static_cast<int>(Item::kMaxValue); ++i) {
      if (GetItemBounds(static_cast<Item>(i)).Contains(mirrored)) {
        return static_cast<Item>(i);
      }
    }
    return Item::kNone;
  }

  void SetHoveredItem(Item item) {
    if (hovered_item_ != item) {
      hovered_item_ = item;
      SchedulePaint();
    }
  }

  void PaintButton(gfx::Canvas* canvas,
                   SkColor ink,
                   Item item,
                   std::string_view icon) {
    const gfx::Rect bounds = GetMirroredRect(GetItemBounds(item));
    if (hovered_item_ == item && IsEnabled(item)) {
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(SkColorSetA(ink, SkColorGetA(ink) / 8));
      canvas->DrawRoundRect(gfx::RectF(bounds), 7.0f, flags);
    }
    PaintIcon(canvas, icon, bounds, kIconSize, ink,
              IsEnabled(item) ? 0.9f : 0.35f);
  }

  void PaintDetails(gfx::Canvas* canvas, SkColor ink) {
    const SkColor faint_ink = SkColorSetA(ink, SkColorGetA(ink) * 0.7f);
    PaintButton(canvas, ink, Item::kStop, "close");
    if (IsEnabled(Item::kPictureInPicture)) {
      PaintButton(canvas, ink, Item::kPictureInPicture, "to-pip");
    }

    gfx::Rect line = GetItemBounds(Item::kTitle);
    line.set_height(line.height() / 2);
    const auto paint_line = [&](const std::u16string& text,
                                const gfx::FontList& font_list, SkColor color,
                                int offset) {
      const auto render_text = gfx::RenderText::CreateRenderText();
      render_text->SetText(text);
      render_text->SetFontList(font_list);
      render_text->SetColor(color);
      render_text->SetElideBehavior(gfx::FADE_TAIL);
      gfx::Rect bounds = line;
      bounds.Inset(gfx::Insets().set_left(-offset));
      render_text->SetDisplayRect(GetMirroredRect(bounds));
      canvas->Save();
      canvas->ClipRect(GetMirroredRect(line));
      render_text->Draw(canvas);
      canvas->Restore();
      line.Offset(0, line.height());
    };
    paint_line(metadata_.title, GetTitleFontList(), ink, GetTitleOffset());
    paint_line(
        metadata_.artist.empty() ? metadata_.source_title : metadata_.artist,
        GetSmallFontList(), faint_ink, /*offset=*/0);

    if (!HasDuration()) {
      return;
    }
    const base::TimeDelta position =
        dragged_position_.value_or(position_->GetPosition());
    const gfx::Rect bar = GetItemBounds(Item::kProgress);
    gfx::Rect time = bar;
    time.set_x(GetCardBounds().x() + kPadding);
    time.set_width(bar.x() - time.x());
    canvas->DrawStringRectWithFlags(
        global_media_controls::GetFormattedDuration(position),
        GetSmallFontList(), faint_ink, GetMirroredRect(time),
        gfx::Canvas::TEXT_ALIGN_LEFT);
    time.set_x(bar.right());
    canvas->DrawStringRectWithFlags(GetDurationText(), GetSmallFontList(),
                                    faint_ink, GetMirroredRect(time),
                                    gfx::Canvas::TEXT_ALIGN_RIGHT);

    const bool is_active =
        dragged_position_ || hovered_item_ == Item::kProgress;
    gfx::RectF track(bar);
    track.ClampToCenteredSize(gfx::SizeF(bar.width(), is_active ? 5.0f : 3.0f));
    const float radius = track.height() / 2.0f;
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SkColorSetA(ink, SkColorGetA(ink) / 4));
    canvas->DrawRoundRect(track, radius, flags);
    const float progress =
        std::clamp(position / position_->duration(), 0.0, 1.0);
    track.set_width(std::max(track.height(), track.width() * progress));
    flags.setColor(ink);
    canvas->DrawRoundRect(track, radius, flags);
  }

  void DragProgress(const ui::MouseEvent& event) {
    if (HasDuration()) {
      const gfx::Rect bar = GetItemBounds(Item::kProgress);
      dragged_position_ =
          position_->duration() *
          std::clamp((event.x() - bar.x()) / std::max(1.0, 1.0 * bar.width()),
                     0.0, 1.0);
      SchedulePaint();
    }
  }

  const raw_ptr<BrowserWindowInterface> browser_;
  const raw_ptr<const WindowSpaces> spaces_;
  const base::RepeatingCallback<SkColor()> get_ink_;

  // Tells when something in this profile starts to play.
  mojo::Remote<media_session::mojom::AudioFocusManager> audio_focus_;
  mojo::Receiver<media_session::mojom::AudioFocusObserver> focus_receiver_{
      this};
  // Tells about what's playing in web_contents().
  mojo::Receiver<media_session::mojom::MediaSessionObserver> session_receiver_{
      this};
  // What has started last.
  base::WeakPtr<content::WebContents> latest_;
  media_session::mojom::MediaSessionInfoPtr info_;
  media_session::MediaMetadata metadata_;
  std::vector<MediaSessionAction> actions_;
  std::optional<media_session::MediaPosition> position_;

  gfx::SlideAnimation appearance_{this};
  gfx::SlideAnimation expansion_{this};
  base::RepeatingTimer timer_;
  base::TimeTicks title_start_;
  Item hovered_item_ = Item::kNone;
  // Where the user has dragged the progress to.
  std::optional<base::TimeDelta> dragged_position_;
};

BEGIN_METADATA(MediaPlayer)
END_METADATA

}  // namespace

std::unique_ptr<views::View> CreateMediaPlayer(
    BrowserWindowInterface* browser,
    const WindowSpaces* spaces,
    base::RepeatingCallback<SkColor()> get_ink) {
  return std::make_unique<MediaPlayer>(browser, spaces, std::move(get_ink));
}

}  // namespace loft
