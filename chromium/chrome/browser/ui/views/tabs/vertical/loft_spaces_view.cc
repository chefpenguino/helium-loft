// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_spaces_view.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numeric>
#include <utility>

#include "base/containers/circular_deque.h"
#include "base/functional/callback_helpers.h"
#include "base/i18n/rtl.h"
#include "base/scoped_observation.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/types/optional_util.h"
#include "cc/paint/display_item_list.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/path_effect.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/new_tab_page/prefs/ntp_pref_names.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search/background/ntp_custom_background_service.h"
#include "chrome/browser/themes/theme_service.h"
#include "chrome/browser/themes/theme_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/browser_widget.h"
#include "chrome/browser/ui/views/frame/contents_container_view.h"
#include "chrome/browser/ui/views/frame/contents_web_view.h"
#include "chrome/browser/ui/views/frame/multi_contents_view.h"
#include "chrome/browser/ui/views/frame/vertical_tab_strip_region_view.h"
#include "chrome/browser/ui/views/tabs/common/pinned_tab_container_view.h"
#include "chrome/browser/ui/views/tabs/common/split_tab_view.h"
#include "chrome/browser/ui/views/tabs/common/tab_drag_handler.h"
#include "chrome/browser/ui/views/tabs/common/tab_strip_collection_controller.h"
#include "chrome/browser/ui/views/tabs/common/tab_strip_view.h"
#include "chrome/browser/ui/views/tabs/common/tab_view.h"
#include "chrome/browser/ui/views/tabs/common/unpinned_tab_container_view.h"
#include "chrome/browser/ui/views/tabs/hovercard/tab_hover_card_controller.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_icon_picker.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_icons.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_media_player.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_new_tab.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_new_tab_picker.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_old_look.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_page_colors.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_popover.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_scenery_data.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_theme_editor.h"
#include "chrome/browser/ui/views/tabs/vertical/vertical_new_tab_button.h"
#include "chrome/browser/ui/views/tabs/vertical/vertical_tab_strip_bottom_container.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "third_party/skia/include/effects/SkGradient.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"
#include "ui/compositor/compositor.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/paint_context.h"
#include "ui/events/event.h"
#include "ui/events/event_handler.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/favicon_size.h"
#include "ui/gfx/geometry/linear_gradient.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/text_utils.h"
#include "ui/native_theme/native_theme.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/controls/separator.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/paint_info.h"
#include "ui/views/style/typography.h"
#include "ui/views/style/typography_provider.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_observer.h"
#include "ui/views/view_tracker.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace loft {

namespace {

constexpr int kTitleHeight = 28;
constexpr int kTitleBottomMargin = 6;
constexpr int kDividerHeight = 23;
constexpr int kMinTitleWidth = 80;
constexpr int kMenuButtonSize = 22;
constexpr int kMenuIconSize = 14;
constexpr int kDotsHeight = 26;
constexpr int kDotSize = 6;
constexpr int kDotSpacing = 12;
constexpr int kIconSpacing = 28;
constexpr int kAddIconSize = 16;
constexpr int kPopoverGap = 8;
// The space between the icon and the name of a tab.
constexpr int kLabelSpacing = 7;
constexpr float kNewTabOpacity = 0.7f;

// How quickly things move, see Spring::MoveTo(). Pages follow the fingers a
// tiny bit late, because the events of a touchpad come at another pace than the
// frames of the screen. Without that, the movement would be uneven.
constexpr float kFollowRate = 100.0f;
constexpr float kSlideRate = 21.0f;
// Colors take their time, so that they blend instead of switching.
constexpr float kFadeRate = 10.0f;
constexpr float kFadeFollowRate = 30.0f;
constexpr float kPageFadeRate = 26.0f;

// After a hiccup, things move on from where they are, instead of making up for
// the lost time with a jump.
constexpr base::TimeDelta kFirstStep = base::Hertz(120);
constexpr base::TimeDelta kMaxStep = base::Milliseconds(25);

// If the look of the window changes again before the old one has faded by this
// much, nobody can tell which one is behind it. So there's no need for a copy.
constexpr float kMinFade = 0.15f;
constexpr int kMaxCopies = 3;

// Ozone reports touchpad movement in the units of a mouse wheel, 12 for each
// pixel that the pointer would have moved.
constexpr float kFingerScale = 1.0f / 12.0f;
// How far the fingers move before it's clear whether they scroll or swipe.
constexpr float kAxisLockDistance = 6.0f;
// Swipes that end faster than this always change the space, in pages per
// second.
constexpr float kFlickSpeed = 0.8f;
// How far others would go on from where the fingers were lifted, in seconds.
constexpr float kPush = 0.2f;
// The last part of a swipe, which says how fast the fingers were in the end.
constexpr base::TimeDelta kSpeedWindow = base::Milliseconds(100);
constexpr base::TimeDelta kMinSpeedWindow = base::Milliseconds(8);
constexpr float kMaxOverscroll = 28.0f;
// The pause between two steps with a mouse wheel.
constexpr base::TimeDelta kStepPause = base::Milliseconds(300);

enum Command {
  kRename = 1,
  kChooseIcon,
  kEditTheme,
  kChooseNewTab,
  kMoveBack,
  kMoveForward,
  kToggleSide,
  kNew,
  kDelete,
};

// Paints the part of `view` that is within the clip of `canvas`, including the
// descendants that have their own layers, which View::Paint() leaves out. The
// origin of `canvas` is that of the view, and its units are pixels.
void PaintWithLayers(views::View* view,
                     SkCanvas* canvas,
                     float scale,
                     bool is_root) {
  const SkRect bounds = gfx::RectFToSkRect(
      gfx::ScaleRect(gfx::RectF(view->GetLocalBounds()), scale));
  if (!view->GetVisible() || canvas->quickReject(bounds)) {
    return;
  }

  SkAutoCanvasRestore restore(canvas, /*doSave=*/true);
  if (const ui::Layer* const layer = view->layer()) {
    if (layer->opacity() == 0.0f) {
      return;
    }
    if (layer->opacity() < 1.0f) {
      canvas->saveLayerAlphaf(&bounds, layer->opacity());
    }
    if (layer->GetMasksToBounds()) {
      canvas->clipRect(bounds);
    }
    if (const gfx::LinearGradient& fade = layer->gradient_mask();
        !fade.IsEmpty()) {
      // Lists fade out at the top and the bottom while there's more to scroll.
      const size_t count = fade.step_count();
      std::array<float, gfx::LinearGradient::kMaxStepSize> positions;
      std::array<SkColor4f, gfx::LinearGradient::kMaxStepSize> colors;
      for (size_t i = 0; i < count; ++i) {
        positions[i] = fade.steps()[i].fraction;
        colors[i] = {0.0f, 0.0f, 0.0f, fade.steps()[i].alpha / 255.0f};
      }
      const SkPoint ends[] = {{0.0f, 0.0f}, {0.0f, bounds.height()}};
      canvas->clipShader(
          SkShaders::LinearGradient(ends, {{{colors.data(), count},
                                            {positions.data(), count},
                                            SkTileMode::kClamp},
                                           {}}));
    }
    const gfx::PointF scroll = layer->CurrentScrollOffset();
    canvas->translate(-scroll.x() * scale, -scroll.y() * scale);
  }

  if (view->layer() || is_root) {
    // Views without a layer paint at their position in the parent.
    const gfx::Vector2d position =
        view->layer() ? gfx::Vector2d()
                      : view->GetMirroredPosition().OffsetFromOrigin();
    const gfx::Rect clip =
        gfx::ToEnclosingRect(gfx::ScaleRect(
            gfx::SkRectToRectF(canvas->getLocalClipBounds()), 1.0f / scale)) +
        position;
    const auto list = base::MakeRefCounted<cc::DisplayItemList>();
    view->Paint(views::PaintInfo::CreateRootPaintInfo(
        ui::PaintContext(list.get(), scale, clip, /*is_pixel_canvas=*/true),
        view->size()));
    list->Finalize();

    // Layers start at whole pixels.
    SkAutoCanvasRestore restore_position(canvas, /*doSave=*/true);
    const SkMatrix matrix = canvas->getTotalMatrix();
    canvas->setMatrix(SkMatrix::Translate(
        std::round(matrix.getTranslateX()) - std::round(position.x() * scale),
        std::round(matrix.getTranslateY()) - std::round(position.y() * scale)));
    list->Raster(canvas);
  }

  for (views::View* child : view->children()) {
    SkAutoCanvasRestore restore_child(canvas, /*doSave=*/true);
    const gfx::Point origin = child->GetMirroredBounds().origin();
    canvas->translate(origin.x() * scale, origin.y() * scale);
    PaintWithLayers(child, canvas, scale, /*is_root=*/false);
  }
}

// Moves a view sideways, for every frame of a slide. For layers that only move,
// Chromium would go through all layers of the window each time, as it doesn't
// keep track of them on their own. It does with rounded corners, so they get
// some that nobody can see.
void MoveSideways(views::View* view, float x) {
  constexpr gfx::RoundedCornersF kHiddenCorners(0.01f);
  if (x != 0.0f) {
    view->SetTransform(gfx::Transform::MakeTranslation(x, 0.0f));
    view->layer()->SetFillsBoundsOpaquely(false);
    if (view->layer()->rounded_corner_radii().IsEmpty()) {
      view->layer()->SetIsFastRoundedCorner(true);
      view->layer()->SetRoundedCornerRadius(kHiddenCorners);
    }
    return;
  }

  if (view->layer() &&
      view->layer()->rounded_corner_radii() == kHiddenCorners) {
    view->layer()->SetRoundedCornerRadius(gfx::RoundedCornersF());
  }
  view->SetTransform(gfx::Transform());
}

// Whether a pin belongs to a space, unlike an essential.
bool IsPinnedRow(const views::View* pin) {
  if (views::IsViewClass<SplitTabView>(pin) && !pin->children().empty()) {
    pin = pin->children().front();
  }
  const auto* const tab = views::AsViewClass<TabView>(pin);
  return tab && !tab->pinned();
}

}  // namespace

// The line between the pins and the other tabs of a space. While the pointer is
// in the sidebar, it has a button that closes the latter.
class Divider : public views::Separator {
  METADATA_HEADER(Divider, views::Separator)

 public:
  explicit Divider(TabStripModel* model) : model_(model) {
    SetOrientation(Orientation::kHorizontal);
    SetPreferredLength(kDividerHeight);
    // It moves with the page.
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
  }
  ~Divider() override = default;

  void SetHasButton(bool has_button) {
    if (has_button_ != has_button) {
      has_button_ = has_button;
      SchedulePaint();
    }
  }

  // views::Separator:
  void OnPaint(gfx::Canvas* canvas) override {
    const SkColor color =
        GetColorProvider()->GetColor(kColorTabForegroundActiveFrameActive);
    gfx::Rect line(0, height() / 2, width(), kThickness);
    if (const gfx::Rect button = GetButtonBounds(); !button.IsEmpty()) {
      line.set_width(button.x());
      canvas->DrawStringRectWithFlags(
          kLabel, GetFontList(),
          SkColorSetA(color, is_button_hovered_ ? 0xFF : 0x8C),
          GetMirroredRect(button), gfx::Canvas::TEXT_ALIGN_CENTER);
    }
    canvas->FillRect(GetMirroredRect(line), SkColorSetA(color, 0x24));
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (event.IsOnlyLeftMouseButton() && IsOnButton(event)) {
      WindowSpaces::Get(model_)->CloseLooseTabs();
    }
    return true;
  }
  void OnMouseMoved(const ui::MouseEvent& event) override {
    SetIsButtonHovered(IsOnButton(event));
  }
  void OnMouseExited(const ui::MouseEvent& event) override {
    SetIsButtonHovered(false);
  }

 private:
  static constexpr char16_t kLabel[] = u"Clear";

  static gfx::FontList GetFontList() {
    return views::Label::GetDefaultFontList().DeriveWithSizeDelta(-2);
  }

  gfx::Rect GetButtonBounds() const {
    // It goes away with the tabs, which is after the spaces do.
    const WindowSpaces* const spaces = WindowSpaces::Get(model_);
    if (!spaces || !has_button_ || width() < kMinTitleWidth ||
        spaces->GetLooseTabs().empty()) {
      return gfx::Rect();
    }
    const int button_width = gfx::GetStringWidth(kLabel, GetFontList()) + 12;
    return gfx::Rect(width() - button_width, 0, button_width, height());
  }

  bool IsOnButton(const ui::MouseEvent& event) const {
    return GetMirroredRect(GetButtonBounds()).Contains(event.location());
  }

  void SetIsButtonHovered(bool is_hovered) {
    if (is_button_hovered_ != is_hovered) {
      is_button_hovered_ = is_hovered;
      SchedulePaint();
    }
  }

  const raw_ptr<TabStripModel> model_;
  bool has_button_ = false;
  bool is_button_hovered_ = false;
};

BEGIN_METADATA(Divider)
END_METADATA

// The name of the current space, and a button for its menu. Double-click the
// name to change it.
class SpaceTitle : public views::View,
                   public views::TextfieldController,
                   public views::ViewObserver {
  METADATA_HEADER(SpaceTitle, views::View)

 public:
  SpaceTitle(WindowSpaces* spaces, base::RepeatingClosure show_menu)
      : spaces_(spaces),
        name_(AddChildView(std::make_unique<views::Label>(
            std::u16string_view(),
            views::Label::CustomFont{GetFontList()}))),
        menu_button_(AddChildView(
            views::CreateVectorImageButton(std::move(show_menu)))) {
    name_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    name_->SetAutoColorReadabilityEnabled(false);
    name_->SetSubpixelRenderingEnabled(false);
    // It moves with the page.
    name_->SetPaintToLayer();
    name_->layer()->SetFillsBoundsOpaquely(false);
    menu_button_->SetImageModel(
        views::Button::STATE_NORMAL,
        ui::ImageModel::FromVectorIcon(vector_icons::kKeyboardArrowDownIcon,
                                       kColorTabForegroundInactiveFrameActive,
                                       kMenuIconSize));
    views::InkDrop::Get(menu_button_)
        ->SetBaseColor(kColorTabForegroundActiveFrameActive);
    menu_button_->GetViewAccessibility().SetName(u"Space menu");
    views::InstallCircleHighlightPathGenerator(menu_button_);
    SetBorder(
        views::CreateEmptyBorder(gfx::Insets().set_bottom(kTitleBottomMargin)));
  }
  ~SpaceTitle() override = default;

  base::WeakPtr<SpaceTitle> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }
  views::View* name() { return name_; }
  views::View* menu_button() { return menu_button_; }

  // Shows the name of the space `id`.
  void Show(const std::string& id) {
    id_ = id;
    UpdateName();
  }

  // Shows a place to drop a tab instead of the name.
  void SetDropHint(bool is_shown) {
    if (is_drop_hint_ != is_shown) {
      is_drop_hint_ = is_shown;
      UpdateVisibility();
      SchedulePaint();
    }
  }

  void StartRename() {
    // The name isn't drawn while the sidebar is collapsed.
    const Space* const space = spaces_->list().Find(spaces_->active());
    if (editor_ || !space || !IsDrawn()) {
      return;
    }

    focused_before_.SetView(GetFocusManager()->GetFocusedView());
    editor_ = AddChildView(std::make_unique<views::Textfield>());
    editor_->SetText(space->name);
    editor_->SetFontList(GetFontList());
    editor_->SetController(this);
    editor_->GetViewAccessibility().SetName(u"Space name");
    // It looks like the name itself, just with a cursor in it.
    editor_->SetBackgroundEnabled(false);
    editor_->SetBorder(views::CreateEmptyBorder(GetNameInsets()));
    editor_->RemoveHoverEffect();
    views::FocusRing::Remove(editor_);
    editor_->SetBoundsRect(GetContentsBounds());
    editor_observation_.Observe(editor_);
    editor_->SelectAll(/*reversed=*/false);
    editor_->RequestFocus();
    UpdateVisibility();
  }

  void EndRename(bool save) {
    if (!editor_) {
      return;
    }

    editor_observation_.Reset();
    views::Textfield* const editor = std::exchange(editor_, nullptr);
    const std::u16string name(editor->GetText());
    if (editor->HasFocus()) {
      GetFocusManager()->SetFocusedView(focused_before_.view());
    }
    // This can be a callback from the editor, so it can't be deleted here. It
    // may outlive this if the window is closing.
    editor->SetController(nullptr);
    editor->SetVisible(false);
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
        FROM_HERE, RemoveChildViewT(editor));

    const Space* const space = spaces_->list().Find(spaces_->active());
    if (save && space && !name.empty() && name != space->name) {
      Space renamed = *space;
      renamed.name = name;
      spaces_->list().Update(renamed);
    }
    UpdateVisibility();
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    // There's no room for names while the sidebar is collapsed.
    const bool is_shown =
        available_size.width().value_or(kMinTitleWidth) >= kMinTitleWidth;
    return gfx::Size(
        1, is_shown ? std::max(kTitleHeight, GetFontList().GetHeight() + 8) +
                          GetInsets().height()
                    : 0);
  }

  void Layout(PassKey) override {
    LayoutSuperclass<views::View>(this);
    // Lines up with the icons that close the tabs below.
    const int center_x =
        width() - GetNameInsets().right() - gfx::kFaviconSize / 2;
    menu_button_->SetBounds(
        center_x - kMenuButtonSize / 2,
        GetContentsBounds().CenterPoint().y() - kMenuButtonSize / 2,
        kMenuButtonSize, kMenuButtonSize);
    gfx::Rect name_bounds = GetContentsBounds();
    name_bounds.Inset(GetNameInsets());
    name_bounds.set_width(std::max(0, menu_button_->x() - name_bounds.x()));
    name_->SetBoundsRect(name_bounds);
    if (editor_) {
      editor_->SetBoundsRect(GetContentsBounds());
    }
  }

  void OnPaint(gfx::Canvas* canvas) override {
    views::View::OnPaint(canvas);
    if (is_drop_hint_) {
      PaintDropHint(canvas);
    }
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    UpdateName();
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (event.IsOnlyLeftMouseButton() && event.GetClickCount() == 2) {
      StartRename();
    }
    return true;
  }

  // views::TextfieldController:
  bool HandleKeyEvent(views::Textfield* sender,
                      const ui::KeyEvent& event) override {
    if (event.type() != ui::EventType::kKeyPressed) {
      return false;
    }
    if (event.key_code() == ui::VKEY_RETURN) {
      EndRename(/*save=*/true);
      return true;
    }
    if (event.key_code() == ui::VKEY_ESCAPE) {
      EndRename(/*save=*/false);
      return true;
    }
    return false;
  }

  // views::ViewObserver:
  void OnViewBlurred(views::View* view) override { EndRename(/*save=*/true); }

 private:
  static const gfx::FontList& GetFontList() {
    // A bit smaller than the titles of tabs, like in Dia, as it's bolder.
    ui::ResourceBundle::FontDetails font =
        views::TypographyProvider::Get().GetFontDetails(
            views::style::CONTEXT_LABEL, views::style::STYLE_PRIMARY);
    --font.size_delta;
    font.weight = gfx::Font::Weight::SEMIBOLD;
    return ui::ResourceBundle::GetSharedInstance().GetFontListForDetails(font);
  }

  // Lines up the name with the icons of the tabs below.
  static gfx::Insets GetNameInsets() {
    return gfx::Insets::VH(
        0,
        GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding) +
            GetLayoutConstant(LayoutConstant::kTabHorizontalPadding));
  }

  SkColor GetInk() const {
    return GetColorProvider()->GetColor(kColorTabForegroundActiveFrameActive);
  }

  void UpdateName() {
    const Space* const space = spaces_->list().Find(id_);
    if (space && GetWidget()) {
      name_->SetText(space->name);
      name_->SetEnabledColor(space->theme.Tint(GetInk()));
    }
  }

  void PaintDropHint(gfx::Canvas* canvas) {
    const SkColor color = GetInk();
    gfx::RectF bounds(GetContentsBounds());
    bounds.Inset(gfx::InsetsF::VH(
        0.5f,
        GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding) +
            0.5f));

    constexpr float kDashes[] = {4.0f, 3.0f};
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1.0f);
    flags.setPathEffect(
        cc::PathEffect::MakeDash(kDashes, std::size(kDashes), 0.0f));
    flags.setColor(SkColorSetA(color, 0x73));
    canvas->DrawRoundRect(
        bounds, GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius),
        flags);
    canvas->DrawStringRectWithFlags(
        u"Add to Essentials", views::Label::GetDefaultFontList(),
        SkColorSetA(color, 0xB3), GetContentsBounds(),
        gfx::Canvas::TEXT_ALIGN_CENTER);
  }

  void UpdateVisibility() {
    name_->SetVisible(!editor_ && !is_drop_hint_);
    menu_button_->SetVisible(!editor_ && !is_drop_hint_);
  }

  const raw_ptr<WindowSpaces> spaces_;
  const raw_ptr<views::Label> name_;
  const raw_ptr<views::ImageButton> menu_button_;
  std::string id_;
  bool is_drop_hint_ = false;
  raw_ptr<views::Textfield> editor_ = nullptr;
  views::ViewTracker focused_before_;
  base::ScopedObservation<views::View, views::ViewObserver> editor_observation_{
      this};
  base::WeakPtrFactory<SpaceTitle> weak_factory_{this};
};

BEGIN_METADATA(SpaceTitle)
END_METADATA

// Turns horizontal scrolling over the sidebar into swipes. Touchpads move the
// page along with the fingers, mouse wheels change the space in steps.
class SpacesView::SwipeHandler : public ui::EventHandler {
 public:
  explicit SwipeHandler(SpacesView* view) : view_(view) {
    view_->sidebar_->AddPreTargetHandler(this);
  }
  ~SwipeHandler() override { view_->sidebar_->RemovePreTargetHandler(this); }

  // ui::EventHandler:
  void OnScrollEvent(ui::ScrollEvent* event) override {
    last_scroll_ = event->time_stamp();
    if (view_->all().size() < 2 || view_->sidebar_->IsDragging()) {
      return;
    }

    if (event->type() != ui::EventType::kScroll) {
      // The fingers were lifted, or put down again after a fling.
      knows_lifts_ = true;
      if (Finish(event->time_stamp())) {
        event->SetHandled();
        event->StopPropagation();
      }
      return;
    }

    const gfx::Vector2dF step = gfx::ScaleVector2d(
        gfx::Vector2dF(event->x_offset(), event->y_offset()), kFingerScale);
    steps_.push_back({event->time_stamp(), step.x()});
    DropOldSteps(event->time_stamp());

    distance_ += step;
    if (axis_ == Axis::kUnknown &&
        std::max(std::abs(distance_.x()), std::abs(distance_.y())) >=
            kAxisLockDistance) {
      axis_ = std::abs(distance_.x()) > std::abs(distance_.y())
                  ? Axis::kHorizontal
                  : Axis::kVertical;
      // Start from here, so that the page doesn't jump.
      distance_ = gfx::Vector2dF();
      if (axis_ == Axis::kHorizontal) {
        view_->BeginSwipe();
      }
    }

    // Not all input drivers tell when the fingers are lifted.
    timeout_.Start(
        FROM_HERE, knows_lifts_ ? base::Seconds(1) : base::Milliseconds(150),
        base::BindOnce(&SwipeHandler::OnTimeout, base::Unretained(this)));

    if (axis_ == Axis::kHorizontal) {
      view_->MoveSwipe(distance_.x());
      event->SetHandled();
      event->StopPropagation();
    }
  }

  void OnMouseEvent(ui::MouseEvent* event) override {
    if (event->type() == ui::EventType::kMouseMoved ||
        event->type() == ui::EventType::kMouseEntered) {
      view_->SetIsHovered(true);
    } else if (event->type() == ui::EventType::kMouseExited) {
      view_->SetIsHovered(false);
    }

    if (!event->IsMouseWheelEvent() || view_->sidebar_->IsDragging()) {
      return;
    }

    // Linux sends everything that touchpads do a second time, as if it came
    // from a mouse wheel, even if it has been handled already.
    if (event->time_stamp() == last_scroll_) {
      if (axis_ == Axis::kHorizontal) {
        event->SetHandled();
        event->StopPropagation();
      }
      return;
    }

    const gfx::Vector2d offset = event->AsMouseWheelEvent()->offset();
    if (std::abs(offset.x()) <= std::abs(offset.y())) {
      return;
    }

    event->SetHandled();
    event->StopPropagation();
    // A single push of a tilting wheel can send several events.
    if (event->time_stamp() - last_step_ > kStepPause) {
      last_step_ = event->time_stamp();
      view_->Step(offset.x() < 0 ? 1 : -1);
    }
  }

 private:
  enum class Axis { kUnknown, kHorizontal, kVertical };

  struct Step {
    base::TimeTicks time;
    float x;
  };

  void OnTimeout() {
    // If nothing tells about it, they were probably lifted right away.
    Finish(knows_lifts_ ? base::TimeTicks::Now() : last_scroll_);
  }

  // Returns whether there was a swipe that has ended now.
  bool Finish(base::TimeTicks time) {
    timeout_.Stop();
    distance_ = gfx::Vector2dF();
    const float speed = GetSpeed(time);
    steps_.clear();
    if (std::exchange(axis_, Axis::kUnknown) != Axis::kHorizontal) {
      return false;
    }

    view_->EndSwipe(speed);
    return true;
  }

  void DropOldSteps(base::TimeTicks time) {
    while (!steps_.empty() && steps_.front().time < time - kSpeedWindow) {
      steps_.pop_front();
    }
  }

  // Returns how fast the fingers were at `time`, in pixels per second.
  float GetSpeed(base::TimeTicks time) {
    DropOldSteps(time);
    if (steps_.empty()) {
      return 0.0f;
    }

    // Nothing is known about how long the first step took.
    const float distance = std::accumulate(
        steps_.begin() + 1, steps_.end(), 0.0f,
        [](float sum, const Step& step) { return sum + step.x; });
    return distance /
           std::max(time - steps_.front().time, kMinSpeedWindow).InSecondsF();
  }

  const raw_ptr<SpacesView> view_;
  Axis axis_ = Axis::kUnknown;
  gfx::Vector2dF distance_;
  base::circular_deque<Step> steps_;
  // Whether the input driver tells when the fingers are lifted.
  bool knows_lifts_ = false;
  base::TimeTicks last_scroll_;
  base::TimeTicks last_step_;
  base::OneShotTimer timeout_;
};

// static
void SpacesView::AddTo(VerticalTabStripRegionView* sidebar,
                       views::View* content,
                       BrowserView* browser_view) {
  BrowserWindowInterface* const browser = browser_view->browser();
  SpaceList* const list = SpaceList::Get(browser->GetProfile());
  if (browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL && list) {
    content->AddChildView(
        std::make_unique<SpacesView>(sidebar, content, browser_view, list));
  }
}

// static
void SpacesView::RemoveFrom(views::View* content) {
  for (views::View* child : content->children()) {
    if (auto* const view = views::AsViewClass<SpacesView>(child)) {
      view->Retire();
      content->RemoveChildViewT(view);
      return;
    }
  }
}

SpacesView::SpacesView(VerticalTabStripRegionView* sidebar,
                       views::View* content,
                       BrowserView* browser_view,
                       SpaceList* list)
    : sidebar_(sidebar), content_(content), browser_view_(browser_view) {
  spaces_ = std::make_unique<WindowSpaces>(browser_view->browser(), list, this);
  pages_ = {{.id = spaces_->active()}};
  swipe_handler_ = std::make_unique<SwipeHandler>(this);

  title_ =
      content_
          ->AddChildViewAt(
              std::make_unique<SpaceTitle>(
                  spaces_.get(), base::BindRepeating(&SpacesView::ShowTitleMenu,
                                                     base::Unretained(this))),
              0)
          ->GetWeakPtr();
  title_->Show(spaces_->active());
  title_->set_context_menu_controller(this);
  set_context_menu_controller(this);
  sidebar_->tab_strip_view()->SetTabsSeparator(
      std::make_unique<Divider>(browser_view->browser()->GetTabStripModel()));

  media_player_.SetView(content_->AddChildView(CreateMediaPlayer(
      browser_view->browser(), spaces_.get(),
      base::BindRepeating(&SpacesView::GetInk, base::Unretained(this)))));

  // The new tab row is part of the page, so it has to be able to move with it.
  views::View* const new_tab_row = sidebar_->GetBottomContainer();
  new_tab_row->SetPaintToLayer();
  new_tab_row->layer()->SetFillsBoundsOpaquely(false);
  new_tab_row->layer()->SetOpacity(kNewTabOpacity);
  for (views::View* child : new_tab_row->children()) {
    if (auto* const button = views::AsViewClass<VerticalNewTabButton>(child)) {
      button->SetForegroundColorId(kColorTabForegroundInactiveFrameActive);
    }
  }
  SetPaintToLayer();
  layer()->SetFillsBoundsOpaquely(false);

  constexpr int kModifiers = ui::EF_CONTROL_DOWN | ui::EF_ALT_DOWN;
  AddAccelerator(ui::Accelerator(ui::VKEY_LEFT, kModifiers));
  AddAccelerator(ui::Accelerator(ui::VKEY_RIGHT, kModifiers));
  for (int i = 0; i < 9; ++i) {
    AddAccelerator(ui::Accelerator(
        static_cast<ui::KeyboardCode>(ui::VKEY_1 + i), kModifiers));
  }

  GetViewAccessibility().SetRole(ax::mojom::Role::kGroup);
  GetViewAccessibility().SetName(u"Spaces");

  // Landscapes look best on their own, but it's up to the user.
  PrefService* const prefs = browser_view->GetProfile()->GetPrefs();
  prefs->SetDefaultPrefValue(ntp_prefs::kNtpShortcutsVisible,
                             base::Value(false));
  prefs_.Init(prefs);
  prefs_.AddMultiple(
      {ntp_prefs::kNtpShortcutsVisible, prefs::kNtpCustomBackgroundDict,
       prefs::kNtpCustomBackgroundLocalToDevice},
      base::BindRepeating(&SpacesView::OnNewTabPrefsChanged,
                          base::Unretained(this)));
}

SpacesView::~SpacesView() {
  popover_.reset();
  menu_runner_.reset();
  swipe_handler_.reset();
}

gfx::Size SpacesView::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return gfx::Size(1, kDotsHeight);
}

void SpacesView::AddedToWidget() {
  for (ContentsContainerView* pane :
       browser_view_->multi_contents_view()->contents_container_views()) {
    new_tabs_.push_back(std::make_unique<NewTabPage>(pane->contents_view()));
  }
  OnNewTabPrefsChanged();
  UpdateLook();
  UpdatePageColors();
  // The views of the tabs were there first, and took all pins for essentials.
  TabStripModel* const model = browser_view_->browser()->GetTabStripModel();
  for (int i = 0; i < model->IndexOfFirstNonPinnedTab(); ++i) {
    PinChanged(model->GetTabAtIndex(i));
  }
  tab_drag_subscription_ =
      browser_view_->browser_widget()->RegisterTabDraggingStatusChanged(
          base::IgnoreArgs<bool>(base::BindRepeating(
              &SpacesView::UpdateDropHint, base::Unretained(this))));
}

void SpacesView::RemovedFromWidget() {
  animation_.Reset();
  old_look_.reset();
  old_page_.reset();
}

void SpacesView::OnThemeChanged() {
  views::View::OnThemeChanged();
  // The browser can have switched between light and dark. The views are still
  // being told about it, so the look can't change again right now.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<SpacesView> view) {
                       if (view) {
                         view->UpdateLook();
                         view->UpdatePageColors();
                       }
                       if (view && !view->preview_) {
                         view->UpdateNewTabs(view->spaces_->active(),
                                             /*is_animated=*/true);
                       }
                     },
                     weak_factory_.GetWeakPtr()));
}

void SpacesView::OnPaint(gfx::Canvas* canvas) {
  views::View::OnPaint(canvas);
  const SkColor color = GetInk();
  const auto with_opacity = [color](float opacity) {
    return SkColorSetA(color, base::ClampRound(SkColorGetA(color) * opacity));
  };

  if (all().size() > 1) {
    // How far each space is the current one.
    std::vector<float> shares(all().size());
    float sum = 0.0f;
    for (const Page& page : pages_) {
      shares[IndexOf(page.id)] += GetShare(page);
      sum += GetShare(page);
    }

    const int icon_size = std::min(gfx::kFaviconSize, GetDotSpacing() - 3);
    if (HasIcons()) {
      // Marks the current space, and moves along to the next one.
      gfx::RectF mark(GetDotBounds(0));
      mark.set_x(0.0f);
      for (size_t i = 0; i < shares.size(); ++i) {
        mark.Offset(GetDotBounds(i).x() * shares[i] / sum, 0.0f);
      }
      mark.ClampToCenteredSize(gfx::SizeF(icon_size + 8, icon_size + 8));
      PaintCard(canvas, mark, 7.0f,
                {.color = with_opacity(0.14f),
                 .light = 0.7f,
                 .darkness = GetDarkness(GetBackdrop(), color)});
    }
    for (int i = 0; i < static_cast<int>(all().size()); ++i) {
      const Space& space = all()[i];
      float strength = shares[i] / sum;
      if (!HasRoomForAll()) {
        if (strength == 0.0f) {
          continue;
        }
      } else if (hovered_item_ == i) {
        strength = 1.0f;
      } else {
        strength = std::lerp(GetInactiveStrength(), 1.0f, strength);
      }
      if (!space.icon.empty()) {
        PaintIcon(canvas, space.icon, GetDotBounds(i), icon_size, color,
                  strength);
        continue;
      }
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(with_opacity(strength));
      canvas->DrawCircle(gfx::RectF(GetDotBounds(i)).CenterPoint(),
                         kDotSize / 2.0f, flags);
    }
  }

  gfx::Rect icon_bounds = GetAddButtonBounds();
  if (icon_bounds.IsEmpty()) {
    return;
  }

  const SkColor add_color =
      with_opacity(hovered_item_ == kAddButton ? 1.0f : GetInactiveStrength());
  if (all().size() == 1) {
    // Lines up with the row for new tabs.
    icon_bounds.Inset(gfx::Insets::VH(
        0, GetLayoutConstant(LayoutConstant::kTabHorizontalPadding)));
    gfx::Rect label_bounds = icon_bounds;
    icon_bounds.set_width(gfx::kFaviconSize);
    if (HasAddLabel()) {
      label_bounds.Inset(
          gfx::Insets().set_left(gfx::kFaviconSize + kLabelSpacing));
      canvas->DrawStringRect(u"New space", views::Label::GetDefaultFontList(),
                             add_color, GetMirroredRect(label_bounds));
    }
  }
  icon_bounds.ClampToCenteredSize(gfx::Size(kAddIconSize, kAddIconSize));
  canvas->Translate(GetMirroredRect(icon_bounds).OffsetFromOrigin());
  gfx::PaintVectorIcon(canvas, kAddIcon, kAddIconSize, add_color);
}

bool SpacesView::OnMousePressed(const ui::MouseEvent& event) {
  const int item = GetItemAt(event.location());
  if (event.IsOnlyLeftMouseButton() && item == kAddButton) {
    AddSpace();
  } else if (event.IsOnlyLeftMouseButton() && item != kNoItem) {
    const int next = HasRoomForAll() ? item : (item + 1) % all().size();
    spaces_->SwitchTo(std::string(all()[next].id));
  }
  return true;
}

void SpacesView::OnMouseMoved(const ui::MouseEvent& event) {
  SetHoveredItem(GetItemAt(event.location()));
}

void SpacesView::OnMouseExited(const ui::MouseEvent& event) {
  SetHoveredItem(kNoItem);
}

std::u16string SpacesView::GetRenderedTooltipText(const gfx::Point& p) const {
  const int item = GetItemAt(p);
  if (item == kAddButton) {
    return HasAddLabel() ? std::u16string() : u"New space";
  }
  return item == kNoItem ? std::u16string() : all()[item].name;
}

bool SpacesView::AcceleratorPressed(const ui::Accelerator& accelerator) {
  if (all().size() < 2) {
    return false;
  }

  if (accelerator.key_code() == ui::VKEY_LEFT) {
    Step(-1);
  } else if (accelerator.key_code() == ui::VKEY_RIGHT) {
    Step(1);
  } else {
    const size_t index = accelerator.key_code() - ui::VKEY_1;
    if (index >= all().size()) {
      return false;
    }
    spaces_->SwitchTo(std::string(all()[index].id));
  }
  return true;
}

bool SpacesView::CanHandleAccelerators() const {
  // Also while the sidebar is tucked away.
  return GetWidget() && GetWidget()->IsVisible();
}

void SpacesView::OnAnimationStep(base::TimeTicks time) {
  const base::TimeDelta step =
      last_step_.is_null()
          ? kFirstStep
          : std::clamp(time - last_step_, base::TimeDelta(), kMaxStep);
  last_step_ = time;
  const bool was_sliding =
      position_.is_moving() || pages_.size() > 1 || preview_;
  position_.Step(step);
  fade_.Step(step);
  page_fade_.Step(step);
  if (was_sliding) {
    UpdateSlide();
  }
  UpdateFades();
  if (!position_.is_moving() && !fade_.is_moving() && !page_fade_.is_moving()) {
    animation_.Reset();
  }
}

void SpacesView::OnCompositingShuttingDown(ui::Compositor* compositor) {
  animation_.Reset();
}

void SpacesView::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& point,
    ui::mojom::MenuSourceType source_type) {
  int item = kNoItem;
  if (source == this) {
    gfx::Point local_point = point;
    ConvertPointFromScreen(this, &local_point);
    item = GetItemAt(local_point);
  }
  ShowMenu(item < 0 ? spaces_->active() : all()[item].id,
           gfx::Rect(point, gfx::Size()), views::MenuAnchorPosition::kTopLeft,
           source_type);
}

void SpacesView::ShowTitleMenu() {
  ShowMenu(spaces_->active(), title_->menu_button()->GetAnchorBoundsInScreen(),
           views::MenuAnchorPosition::kTopRight,
           ui::mojom::MenuSourceType::kNone);
}

void SpacesView::ShowMenu(const std::string& id,
                          const gfx::Rect& anchor,
                          views::MenuAnchorPosition position,
                          ui::mojom::MenuSourceType source_type) {
  menu_space_ = id;
  menu_ = std::make_unique<ui::SimpleMenuModel>(this);
  menu_->AddItem(kRename, u"Rename");
  menu_->AddItem(kChooseIcon, u"Change icon…");
  menu_->AddItem(kEditTheme, u"Edit theme…");
  menu_->AddItem(kChooseNewTab, u"Change new tab page…");
  if (all().size() > 1) {
    menu_->AddSeparator(ui::NORMAL_SEPARATOR);
    menu_->AddItem(kMoveBack, u"Move left");
    menu_->AddItem(kMoveForward, u"Move right");
  }
  menu_->AddSeparator(ui::NORMAL_SEPARATOR);
  menu_->AddCheckItem(kToggleSide, u"Sidebar on the right");
  menu_->AddSeparator(ui::NORMAL_SEPARATOR);
  menu_->AddItem(kNew, u"New space");
  if (all().size() > 1) {
    menu_->AddItem(kDelete, u"Delete space");
  }

  menu_runner_ = std::make_unique<views::MenuRunner>(
      menu_.get(), views::MenuRunner::CONTEXT_MENU);
  menu_runner_->RunMenuAt(GetWidget(), nullptr, anchor, position, source_type);
}

void SpacesView::ChooseIcon() {
  const Space* const space = spaces_->list().Find(spaces_->active());
  ShowPopover(
      GetSidebarAnchor(),
      CreateIconPicker(space->icon,
                       sidebar_->GetExpandOnHoverLock(
                           ExpandOnHoverLockType::kKeepCurrentState),
                       base::BindOnce(&SpacesView::SetIcon,
                                      weak_factory_.GetWeakPtr(), space->id)));
}

void SpacesView::SetIcon(const std::string& id, const std::string& icon) {
  if (const Space* const old = spaces_->list().Find(id)) {
    Space space = *old;
    space.icon = icon;
    spaces_->list().Update(space);
  }
  ClosePopover();
}

void SpacesView::EditTheme() {
  const Space* const space = spaces_->list().Find(spaces_->active());
  ShowPopover(GetSidebarAnchor(),
              CreateThemeEditor(
                  space->theme,
                  sidebar_->GetExpandOnHoverLock(
                      ExpandOnHoverLockType::kKeepCurrentState),
                  base::BindRepeating(&SpacesView::SetTheme,
                                      weak_factory_.GetWeakPtr(), space->id)));
}

void SpacesView::SetTheme(const std::string& id,
                          const Theme& theme,
                          bool is_done) {
  if (const Space* const old = spaces_->list().Find(id)) {
    Space space = *old;
    space.theme = theme;
    spaces_->list().Update(space, /*save=*/is_done);
  }
}

void SpacesView::ChooseNewTab(const Popover::Anchor& anchor) {
  const Space* const space = spaces_->list().Find(spaces_->active());
  ShowPopover(anchor,
              CreateNewTabPicker(
                  *space, GetBestScenery(space->theme), prefs_.prefs(),
                  sidebar_->GetExpandOnHoverLock(
                      ExpandOnHoverLockType::kKeepCurrentState),
                  base::BindRepeating(&SpacesView::SetNewTab,
                                      weak_factory_.GetWeakPtr(), space->id)));
}

void SpacesView::SetNewTab(const std::string& id,
                           const NewTabLook& look,
                           bool is_done) {
  if (const Space* const old = spaces_->list().Find(id)) {
    Space space = *old;
    space.new_tab = look;
    spaces_->list().Update(space, /*save=*/is_done);
  }
  if (HasWallpaper(prefs_.prefs())) {
    NtpCustomBackgroundService::ResetNtpTheme(browser_view_->GetProfile());
  }
}

void SpacesView::ShowPopover(const Popover::Anchor& anchor,
                             std::unique_ptr<views::View> contents) {
  // Holds back previews of tabs, which would cover it.
  base::OnceClosure show_previews = base::DoNothingWithBoundArgs(
      sidebar_->GetHoverCardController()->GetHoverCardHideLock());
  popover_ = std::make_unique<Popover>(
      anchor, std::move(contents),
      base::BindOnce(&SpacesView::ClosePopover, base::Unretained(this))
          .Then(std::move(show_previews)));
}

Popover::Anchor SpacesView::GetSidebarAnchor() {
  // There's no title while the sidebar is collapsed.
  views::View* view = this;
  if (title_->IsDrawn() && title_->height()) {
    view = title_.get();
  }
  const auto get_bounds = [](const views::View* view,
                             const views::View* sidebar) {
    gfx::Rect bounds = sidebar->GetBoundsInScreen();
    bounds.Outset(gfx::Outsets::VH(0, kPopoverGap));
    const gfx::Rect row = view->GetBoundsInScreen();
    bounds.set_y(row.y());
    bounds.set_height(row.height());
    return bounds;
  };
  // The sidebar can be on either side of the window, and this view is at its
  // bottom.
  const gfx::Point middle =
      GetWidget()->GetWindowBoundsInScreen().CenterPoint();
  const bool is_right =
      sidebar_->GetBoundsInScreen().CenterPoint().x() > middle.x();
  const bool is_low = view->GetBoundsInScreen().y() > middle.y();
  using Border = views::BubbleBorder;
  return {.view = view,
          .get_bounds = base::BindRepeating(get_bounds, base::Unretained(view),
                                            base::Unretained(sidebar_.get())),
          .arrow = is_right
                       ? (is_low ? Border::RIGHT_BOTTOM : Border::RIGHT_TOP)
                       : (is_low ? Border::LEFT_BOTTOM : Border::LEFT_TOP)};
}

void SpacesView::ClosePopover() {
  // One of its views can be handling an event right now.
  if (popover_) {
    popover_->widget()->Hide();
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
        FROM_HERE, std::move(popover_));
  }
}

bool SpacesView::IsCommandIdChecked(int command_id) const {
  return command_id == kToggleSide &&
         tabs::VerticalTabStripStateController::From(browser_view_->browser())
             ->IsTabStripRightAligned();
}

bool SpacesView::IsCommandIdEnabled(int command_id) const {
  switch (command_id) {
    case kRename:
      return title_->IsDrawn();
    case kMoveBack:
      return IndexOf(menu_space_) > 0;
    case kMoveForward:
      return IndexOf(menu_space_) < static_cast<int>(all().size()) - 1;
    default:
      return true;
  }
}

void SpacesView::ExecuteCommand(int command_id, int event_flags) {
  SpaceList& list = spaces_->list();
  switch (command_id) {
    case kRename:
      spaces_->SwitchTo(menu_space_);
      title_->StartRename();
      break;
    case kChooseIcon:
      spaces_->SwitchTo(menu_space_);
      ChooseIcon();
      break;
    case kEditTheme:
      spaces_->SwitchTo(menu_space_);
      EditTheme();
      break;
    case kChooseNewTab:
      spaces_->SwitchTo(menu_space_);
      ChooseNewTab(GetSidebarAnchor());
      break;
    case kMoveBack:
      list.Move(menu_space_, -1);
      break;
    case kMoveForward:
      list.Move(menu_space_, 1);
      break;
    case kToggleSide:
      tabs::VerticalTabStripStateController::From(browser_view_->browser())
          ->SetTabStripRightAligned(!IsCommandIdChecked(kToggleSide));
      break;
    case kNew:
      AddSpace();
      break;
    case kDelete:
      list.Remove(menu_space_);
      break;
  }
}

void SpacesView::OnMenuWillShow(ui::SimpleMenuModel* source) {
  menu_lock_ =
      sidebar_->GetExpandOnHoverLock(ExpandOnHoverLockType::kKeepCurrentState);
}

void SpacesView::MenuClosed(ui::SimpleMenuModel* source) {
  menu_lock_.reset();
}

void SpacesView::WillSwitchSpace(const std::string& id) {
  swipe_start_.reset();
  preview_.reset();
  if (CanAnimate() && IsDrawn()) {
    // After a swipe, its page is there already.
    if (real_page().id != id) {
      const auto page = std::ranges::find(pages_, id, &Page::id);
      const bool is_further = IndexOf(id) > IndexOf(spaces_->active());
      AddPage(id, page != pages_.end() ? page->place
                  : is_further ? base::ClampCeil(position_.value()) + 1
                               : base::ClampFloor(position_.value()) - 1);
    }
    home_ = real_page().place;
    position_.SettleAt(home_, kSlideRate);
  } else {
    RememberScrollPosition();
    GoToPage(id);
  }

  if (CanAnimate() && browser_view_->multi_contents_view()
                          ->GetActiveContentsView()
                          ->web_contents()) {
    old_page_ = std::make_unique<OldPage>(browser_view_, std::move(old_page_));
    page_fade_.Stop(0.0f);
    page_fade_.MoveTo(1.0f, kPageFadeRate);
    for (const std::unique_ptr<NewTabPage>& page : new_tabs_) {
      page->BeginFade();
    }
  }
  const std::optional<Scenery> scenery = CreateScenery(id);
  for (const std::unique_ptr<NewTabPage>& page : new_tabs_) {
    page->SetNext(scenery);
  }
}

void SpacesView::DidSwitchSpace() {
  UpdateLook();
  MovePages();

  // Tabs may be in the middle of being added or removed right now, so lay them
  // out when that's done. Until then, the old page may still be there as well.
  const auto task_runner = base::SequencedTaskRunner::GetCurrentDefault();
  task_runner->PostTask(
      FROM_HERE, base::BindOnce(&SpacesView::ShowPage,
                                weak_factory_.GetWeakPtr(), spaces_->active()));
  task_runner->PostTask(
      FROM_HERE,
      base::BindOnce(&SpacesView::UpdateNewTabs, weak_factory_.GetWeakPtr(),
                     spaces_->active(), /*is_animated=*/true));
  Animate();
}

void SpacesView::SpacesChanged() {
  EndSlide();
  UpdateLook();
  UpdatePageColors();
  UpdateNewTabs(spaces_->active(), /*is_animated=*/true);
  ShowPage(spaces_->active());
}

void SpacesView::TabsChanged() {
  // The window gives tabs that come into view its own colors, and does that
  // later than this. Many can come or go at once.
  if (!std::exchange(will_assign_page_colors_, true)) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&SpacesView::AssignPageColors,
                                  weak_factory_.GetWeakPtr()));
  }
}

void SpacesView::HiddenTabsAdded() {
  // They can have been laid out before anyone knew where they belong.
  TabStripView* const tabs = sidebar_->tab_strip_view();
  tabs->GetPinnedTabsContainer()->InvalidateLayout();
  tabs->GetUnpinnedTabsContainer()->InvalidateLayout();
}

void SpacesView::LookPreviewed() {
  SetBackdrop(spaces_->active());
  UpdateNewTabs(spaces_->active(), /*is_animated=*/false);
}

void SpacesView::PinChanged(tabs::TabInterface* tab) {
  if (views::View* const view = sidebar_->GetTabAnchorView(tab->GetHandle())) {
    static_cast<TabView*>(view)->OnTileChanged();
  }
  sidebar_->tab_strip_view()->GetPinnedTabsContainer()->InvalidateLayout();
  UpdateDropHint();
}

const Backdrop* SpacesView::GetBackdrop() const {
  return base::OptionalToPtr(backdrop_);
}

bool SpacesView::HasScenery() const {
  return !new_tabs_.empty() && new_tabs_.front()->has_scenery();
}

void SpacesView::ChooseScenery() {
  // The button is in the corner of the page.
  views::View* const page =
      browser_view_->multi_contents_view()->GetActiveContentsView();
  ChooseNewTab({.view = page,
                .get_bounds = base::BindRepeating(
                    [](const views::View* page) {
                      gfx::Rect bounds = page->GetBoundsInScreen();
                      bounds.Inset(16);
                      gfx::Rect button(bounds.bottom_right(), gfx::Size());
                      button.Outset(gfx::Outsets::TLBR(40 + kPopoverGap, 40, 0,
                                                       kPopoverGap));
                      return button;
                    },
                    base::Unretained(page)),
                .arrow = views::BubbleBorder::BOTTOM_RIGHT});
}

void SpacesView::Retire() {
  popover_.reset();
  title_->EndRename(/*save=*/false);
  GoToPage(spaces_->active());
  old_look_.reset();
  old_page_.reset();

  backdrop_.reset();
  BrowserWidget* const window = browser_view_->browser_widget();
  window->SetColorOverrides({});
  RepaintBackdrops(window);
  for (tabs::TabInterface* tab :
       *browser_view_->browser()->GetTabStripModel()) {
    tab->GetContents()->SetColorProviderSource(window);
  }

  new_tabs_.clear();
  prefs_.prefs()->SetDefaultPrefValue(ntp_prefs::kNtpShortcutsVisible,
                                      base::Value(true));

  content_->RemoveChildViewT(title_.get());
  content_->RemoveChildViewT(media_player_.view());
}

const std::vector<Space>& SpacesView::all() const {
  return spaces_->list().spaces();
}

int SpacesView::IndexOf(const std::string& id) const {
  return std::ranges::find(all(), id, &Space::id) - all().begin();
}

void SpacesView::Step(int offset) {
  const int index = IndexOf(spaces_->active()) + offset;
  if (index >= 0 && index < static_cast<int>(all().size())) {
    spaces_->SwitchTo(std::string(all()[index].id));
  }
}

void SpacesView::AddSpace() {
  spaces_->SwitchTo(spaces_->list().Add());
  // The new tab that was just opened takes the focus first.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<SpacesView> view) {
                       if (view) {
                         view->title_->StartRename();
                       }
                     },
                     weak_factory_.GetWeakPtr()));
}

void SpacesView::BeginSwipe() {
  // The pages may still be moving because of the previous one.
  swipe_start_ = position_.value();
}

void SpacesView::MoveSwipe(float x) {
  if (!swipe_start_) {
    // Another space was opened in the meantime.
    return;
  }

  const float width = std::max(1, content_->width());
  const float distance = (base::i18n::IsRTL() ? x : -x) / width;
  float offset = std::clamp(*swipe_start_ + distance - home_, -1.0f, 1.0f);
  if (!GetNeighbor(home_ + (offset > 0.0f ? 1 : -1))) {
    // There's nothing on this side, so the page only gives a little.
    offset = kMaxOverscroll * std::tanh(offset * width / 120.0f) / width;
  }
  position_.MoveTo(home_ + offset, kFollowRate);
  Animate();
}

void SpacesView::EndSwipe(float speed) {
  if (!swipe_start_) {
    return;
  }

  const float moved = position_.target() - *swipe_start_;
  swipe_start_.reset();
  speed /= std::max(1, content_->width());
  if (!base::i18n::IsRTL()) {
    speed = -speed;
  }
  // Going back quickly means to stay.
  const int step = std::abs(speed) > kFlickSpeed
                       ? (speed * moved > 0.0f ? (speed > 0.0f ? 1 : -1) : 0)
                       : std::clamp(base::ClampRound(position_.target() -
                                                     home_ + speed * kPush),
                                    -1, 1);
  const Space* const space = step ? GetNeighbor(home_ + step) : nullptr;
  if (space) {
    spaces_->SwitchTo(std::string(space->id));
    return;
  }

  if (CanAnimate()) {
    position_.SettleAt(home_, kSlideRate);
    Animate();
  } else {
    EndSlide();
  }
  UpdateLook();
}

void SpacesView::UpdatePreview() {
  const float offset = position_.value() - home_;
  if (swipe_start_ && offset != 0.0f) {
    const int place = home_ + (offset > 0.0f ? 1 : -1);
    // If the pages were still moving when the swipe began, it isn't on the way
    // to another space until it has passed that point.
    const float start = (*swipe_start_ - home_) * offset > 0.0f
                            ? *swipe_start_
                            : static_cast<float>(home_);
    const Space* const space = GetNeighbor(place);
    if (space && (!preview_ || preview_->place != place) &&
        std::abs(offset) > std::abs(start - home_)) {
      preview_ = Preview{.id = space->id,
                         .place = place,
                         .start = start,
                         .scenery = CreateScenery(space->id),
                         .has_look = CreateBackdrop(space->id) !=
                                     CreateBackdrop(spaces_->active())};
      if (CreateBackdrop(preview_->id) != applied_backdrop_) {
        SetLook(preview_->id);
      }
    }
  }
  if (!preview_) {
    return;
  }

  const float progress = std::clamp((position_.value() - preview_->start) /
                                        (preview_->place - preview_->start),
                                    0.0f, 1.0f);
  if (preview_->has_look && swipe_start_) {
    fade_.MoveTo(progress, kFadeFollowRate);
  }
  if (preview_->scenery) {
    // The light in new tabs follows the fingers.
    for (const std::unique_ptr<NewTabPage>& page : new_tabs_) {
      page->Track(*preview_->scenery, progress);
    }
  }
}

void SpacesView::Animate() {
  if (!animation_.IsObserving() && GetWidget() &&
      GetWidget()->GetCompositor()) {
    last_step_ = base::TimeTicks();
    animation_.Observe(GetWidget()->GetCompositor());
  }
}

void SpacesView::UpdateSlide() {
  // The space whose page has just come into view.
  std::string new_id;
  if (swipe_start_) {
    const float position = position_.value();
    for (const int place :
         {base::ClampFloor(position), base::ClampCeil(position)}) {
      const Space* const space = GetNeighbor(place);
      if (space && !std::ranges::contains(pages_, place, &Page::place)) {
        new_id = space->id;
        AddPage(new_id, place);
      }
    }
  }
  if (!new_id.empty()) {
    spaces_->Preview(new_id);
    ShowPage(new_id);
  } else {
    // This may change what everything looks like. Along with a new page, that
    // would take too long for one frame. It comes before the views move, as
    // there would be nothing to copy anymore otherwise.
    UpdatePreview();
  }
  if (!swipe_start_ && !position_.is_moving() &&
      (pages_.size() > 1 || preview_)) {
    EndSlide();
  } else {
    MovePages();
  }
}

void SpacesView::UpdateFades() {
  if (old_page_) {
    const float fade = page_fade_.value();
    old_page_->SetOpacity(1.0f - fade);
    for (const std::unique_ptr<NewTabPage>& page : new_tabs_) {
      page->SetFade(fade);
    }
    if (!page_fade_.is_moving()) {
      old_page_.reset();
      for (const std::unique_ptr<NewTabPage>& page : new_tabs_) {
        page->EndFade();
      }
    }
  }

  if (!old_look_) {
    return;
  }
  const float old_darkness =
      old_look_->backdrop() ? old_look_->backdrop()->darkness() : 1.0f;
  if (preview_ || fade_.is_moving()) {
    old_look_->SetOpacity(1.0f - fade_.value());
  } else {
    if (fade_.value() == 0.0f) {
      // After a swipe that was canceled, the old look is there to stay.
      ApplyLook(spaces_->active());
    }
    old_look_.reset();
    fade_.Stop(1.0f);
  }

  // The rest changes its colors on its own.
  SchedulePaint();
  if (media_player_.view()) {
    media_player_.view()->SchedulePaint();
  }
  const float darkness = backdrop_ && backdrop_->is_dark() ? 1.0f : 0.0f;
  if (backdrop_ && darkness != old_darkness) {
    backdrop_->set_darkness(std::lerp(old_darkness, darkness, fade_.value()));
    TabStripView* const tabs = sidebar_->tab_strip_view();
    tabs->GetPinnedTabsContainer()->SchedulePaint();
    tabs->GetUnpinnedTabsContainer()->SchedulePaint();
  }
}

void SpacesView::AddPage(const std::string& id, int place) {
  RememberScrollPosition();
  if (GetShare(real_page()) > 0.0f && real_page().place != place) {
    real_page().picture = content_->AddChildView(TakePicture());
  }
  std::erase_if(pages_, [this, place](Page& page) {
    if (page.picture && page.place != place && GetShare(page) > 0.0f) {
      return false;
    }
    RemovePicture(page);
    return true;
  });
  pages_.push_back({.id = id, .place = place});
  // Keeps the pages from sliding over the web page.
  content_->layer()->SetMasksToBounds(true);
}

void SpacesView::RemovePicture(Page& page) {
  if (views::ImageView* const picture = std::exchange(page.picture, nullptr)) {
    content_->RemoveChildViewT(picture);
  }
}

float SpacesView::GetShare(const Page& page) const {
  return std::max(1.0f - std::abs(page.place - position_.value()), 0.0f);
}

const Space* SpacesView::GetNeighbor(int place) const {
  const int step = place - home_;
  const int index = IndexOf(spaces_->active()) + step;
  return std::abs(step) <= 1 && index >= 0 &&
                 index < static_cast<int>(all().size())
             ? &all()[index]
             : nullptr;
}

void SpacesView::GoToPage(const std::string& id) {
  for (Page& page : pages_) {
    RemovePicture(page);
  }
  pages_ = {{.id = id}};
  position_.Stop(0.0f);
  home_ = 0;
  content_->layer()->SetMasksToBounds(false);
  MovePages();
}

void SpacesView::EndSlide() {
  const std::string id = spaces_->active();
  const bool is_canceled = real_page().id != id;
  const bool had_preview = preview_.has_value();
  swipe_start_.reset();
  preview_.reset();
  GoToPage(id);
  if (is_canceled) {
    spaces_->Preview(id);
    ShowPage(id);
  }
  if (had_preview) {
    UpdateNewTabs(id, /*is_animated=*/true);
  }
}

std::unique_ptr<views::ImageView> SpacesView::TakePicture() {
  const std::vector<views::View*> page = GetPageViews();
  const auto get_visible_bounds = [this](views::View* view) {
    return views::View::ConvertRectToTarget(view, content_,
                                            view->GetVisibleBounds());
  };
  gfx::Rect bounds;
  for (views::View* view : page) {
    // It can be on the move.
    view->SetTransform(gfx::Transform());
    bounds.Union(get_visible_bounds(view));
  }

  const float scale = GetWidget()->GetCompositor()->device_scale_factor();
  SkBitmap bitmap;
  bitmap.allocN32Pixels(base::ClampCeil(bounds.width() * scale),
                        base::ClampCeil(bounds.height() * scale));
  bitmap.eraseColor(SK_ColorTRANSPARENT);
  SkCanvas canvas(bitmap, SkSurfaceProps());
  for (views::View* view : page) {
    SkAutoCanvasRestore restore(&canvas, /*doSave=*/true);
    // Rows of pins can be scrolled out of view partly.
    const gfx::Rect visible = view->GetVisibleBounds();
    const gfx::Vector2d offset = get_visible_bounds(view).origin() -
                                 visible.OffsetFromOrigin() - bounds.origin();
    canvas.translate(offset.x() * scale, offset.y() * scale);
    canvas.clipRect(
        gfx::RectFToSkRect(gfx::ScaleRect(gfx::RectF(visible), scale)));
    PaintWithLayers(view, &canvas, scale, /*is_root=*/true);
  }

  auto picture = std::make_unique<views::ImageView>();
  picture->SetProperty(views::kViewIgnoredByLayoutKey, true);
  picture->SetCanProcessEventsWithinSubtree(false);
  picture->SetImage(ui::ImageModel::FromImageSkia(
      gfx::ImageSkia::CreateFromBitmap(bitmap, scale)));
  picture->SetPaintToLayer();
  picture->layer()->SetFillsBoundsOpaquely(false);
  picture->SetBoundsRect(content_->GetMirroredRect(bounds));
  return picture;
}

void SpacesView::MovePages() {
  const float width = content_->width() * (base::i18n::IsRTL() ? -1 : 1);
  const auto get_x = [&](const Page& page) {
    return (page.place - position_.value()) * width;
  };
  for (const Page& page : pages_) {
    if (page.picture) {
      MoveSideways(page.picture, get_x(page));
    }
  }
  SchedulePaint();

  const std::vector<views::View*> page = GetPageViews();
  for (views::View* view : page) {
    MoveSideways(view, get_x(real_page()));
  }
  // The pins that belong to the page change along with it.
  if (TabStripView* const tabs = sidebar_->tab_strip_view()) {
    for (views::View* pin : tabs->GetPinnedTabsContainer()->children()) {
      if (!std::ranges::contains(page, pin)) {
        MoveSideways(pin, 0.0f);
      }
    }
  }
}

void SpacesView::ShowPage(const std::string& id) {
  if (!GetWidget()) {
    return;
  }

  title_->Show(id);
  TabStripView* const tabs = sidebar_->tab_strip_view();
  tabs->GetPinnedTabsContainer()->InvalidateLayout();
  tabs->GetUnpinnedTabsContainer()->InvalidateLayout();
  GetWidget()->LayoutRootViewIfNecessary();
  tabs->unpinned_tabs_scroll_view()->ScrollToOffset(
      gfx::PointF(0.0f, scroll_positions_[id]));
  MovePages();
  if (id == spaces_->active()) {
    // Scrolls on if the active tab isn't in view there.
    tabs->OnActiveTabChanged(
        browser_view_->browser()->GetTabStripModel()->GetActiveTab());
  }
}

void SpacesView::RememberScrollPosition() {
  scroll_positions_[real_page().id] = sidebar_->tab_strip_view()
                                          ->unpinned_tabs_scroll_view()
                                          ->CurrentOffset()
                                          .y();
}

std::vector<views::View*> SpacesView::GetPageViews() const {
  std::vector<views::View*> page = {title_->name(),
                                    sidebar_->GetBottomContainer()};
  if (const TabStripView* const tabs = sidebar_->tab_strip_view()) {
    page.push_back(tabs->GetTabsSeparator());
    page.push_back(tabs->unpinned_tabs_scroll_view());
    for (views::View* pin : tabs->GetPinnedTabsContainer()->children()) {
      if (pin->GetVisible() && IsPinnedRow(pin)) {
        page.push_back(pin);
      }
    }
  }
  return page;
}

void SpacesView::UpdateLook() {
  if (!GetWidget()) {
    return;
  }

  const std::string id =
      swipe_start_ && preview_ ? preview_->id : spaces_->active();
  const std::optional<Backdrop> backdrop = CreateBackdrop(id);
  if (backdrop == applied_backdrop_) {
    // It can still show one that wasn't saved.
    SetBackdrop(id);
    fade_.SettleAt(1.0f, kFadeRate);
  } else if (old_look_ && old_look_->Shows(backdrop)) {
    // A swipe was canceled. The window gets its colors back when the copy
    // covers it completely.
    fade_.SettleAt(0.0f, kFadeRate);
  } else {
    SetLook(id);
    fade_.SettleAt(1.0f, kFadeRate);
  }
  Animate();
}

void SpacesView::SetLook(const std::string& id) {
  if (!CanAnimate()) {
    old_look_.reset();
    fade_.Stop(1.0f);
  } else if (!old_look_ || (fade_.value() > kMinFade &&
                            old_look_->CountCopies() < kMaxCopies)) {
    const SkColor ink = GetInk();
    old_look_ = std::make_unique<OldLook>(
        browser_view_, content_, popover_ ? popover_->widget() : nullptr,
        backdrop_, ink, std::move(old_look_));
    fade_.Stop(0.0f);
  }
  ApplyLook(id);
}

void SpacesView::ApplyLook(const std::string& id) {
  applied_backdrop_ = CreateBackdrop(id);
  SetBackdrop(id);
  browser_view_->browser_widget()->SetColorOverrides(GetColorOverrides(id));
}

BrowserWidget::ColorOverrides SpacesView::GetColorOverrides(
    const std::string& id) const {
  const std::optional<Backdrop> backdrop = CreateBackdrop(id);
  if (!backdrop) {
    return {};
  }

  using ColorMode = ui::ColorProviderKey::ColorMode;
  const Theme& theme = spaces_->list().Find(id)->theme;
  BrowserWidget::ColorOverrides overrides;
  if (theme.scheme != Theme::Scheme::kAuto) {
    overrides.mode = backdrop->is_dark() ? ColorMode::kDark : ColorMode::kLight;
  }
  overrides.user_color = theme.colors.front();
  return overrides;
}

void SpacesView::UpdatePageColors() {
  if (!GetWidget()) {
    return;
  }

  for (const Space& space : all()) {
    std::unique_ptr<PageColors>& colors = page_colors_[space.id];
    if (!colors) {
      colors = std::make_unique<PageColors>(browser_view_->browser_widget());
    }
    colors->Update(GetColorOverrides(space.id));
  }
  AssignPageColors();
  std::erase_if(page_colors_, [this](const auto& colors) {
    return !spaces_->list().Find(colors.first);
  });
}

void SpacesView::AssignPageColors() {
  will_assign_page_colors_ = false;
  for (tabs::TabInterface* tab :
       *browser_view_->browser()->GetTabStripModel()) {
    const std::string* id = spaces_->list().SpaceOf(tab);
    if (spaces_->list().IsEssential(tab)) {
      // These are in all spaces.
      id = tab->IsVisible() ? &spaces_->active() : nullptr;
    }
    if (id && page_colors_.contains(*id)) {
      tab->GetContents()->SetColorProviderSource(page_colors_[*id].get());
    }
  }
}

std::optional<Backdrop> SpacesView::CreateBackdrop(
    const std::string& id) const {
  const Space* const space = spaces_->list().Find(id);
  if (!GetWidget() || !space || space->theme.colors.empty()) {
    return std::nullopt;
  }

  return Backdrop(space->theme, IsDark(space->theme));
}

bool SpacesView::IsDark(const Theme& theme) const {
  // Without colors, the window looks like the browser does.
  if (theme.scheme != Theme::Scheme::kAuto && !theme.colors.empty()) {
    return theme.scheme == Theme::Scheme::kDark;
  }
  const auto preferred =
      ThemeServiceFactory::GetForProfile(browser_view_->GetProfile())
          ->GetBrowserColorScheme();
  return preferred == ThemeService::BrowserColorScheme::kSystem
             ? GetNativeTheme()->preferred_color_scheme() ==
                   ui::NativeTheme::PreferredColorScheme::kDark
             : preferred == ThemeService::BrowserColorScheme::kDark;
}

void SpacesView::UpdateNewTabs(const std::string& id, bool is_animated) {
  const std::optional<Scenery> scenery = CreateScenery(id);
  for (const std::unique_ptr<NewTabPage>& page : new_tabs_) {
    page->Show(scenery, is_animated);
  }
}

std::optional<Scenery> SpacesView::CreateScenery(const std::string& id) const {
  const Space* const space = spaces_->list().Find(id);
  if (!GetWidget() || !space || HasWallpaper(prefs_.prefs())) {
    return std::nullopt;
  }

  const Theme& theme = space->theme;
  const NewTabLook& look = space->new_tab;
  if (look.scene == kPlainNewTab) {
    return Scenery{
        .scene = Scenery::kPlain,
        .plain_color = theme.GetPlainColors(IsDark(theme))[look.plain_color]};
  }

  Scenery scenery = GetBestScenery(theme);
  const base::span<const Scene> scenes = GetScenes();
  const auto scene = std::ranges::find(scenes, look.scene, &Scene::name);
  if (scene != scenes.end()) {
    scenery.scene = scene - scenes.begin();
  }
  scenery.dimming = look.dimming;
  return scenery;
}

Scenery SpacesView::GetBestScenery(const Theme& theme) const {
  return {.scene = FindScene(theme),
          .tones = theme.GetTones(),
          .saturation = theme.colors.empty() ? 1.0f : theme.GetOpacity(),
          .is_dark = IsDark(theme)};
}

void SpacesView::OnNewTabPrefsChanged() {
  for (const std::unique_ptr<NewTabPage>& page : new_tabs_) {
    page->SetHasShortcuts(
        prefs_.prefs()->GetBoolean(ntp_prefs::kNtpShortcutsVisible));
  }
  UpdateNewTabs(spaces_->active(), /*is_animated=*/true);
}

void SpacesView::SetBackdrop(const std::string& id) {
  std::optional<Backdrop> backdrop = CreateBackdrop(id);
  if (!GetWidget() || backdrop == backdrop_) {
    return;
  }

  backdrop_ = std::move(backdrop);
  RepaintBackdrops(GetWidget());
  title_->Show(real_page().id);
}

bool SpacesView::CanAnimate() const {
  return GetWidget() && GetWidget()->IsVisible() &&
         gfx::Animation::ShouldRenderRichAnimation();
}

SkColor SpacesView::GetInk() const {
  const SkColor ink =
      GetColorProvider()->GetColor(kColorTabForegroundActiveFrameActive);
  return old_look_ ? gfx::Tween::ColorValueBetween(fade_.value(),
                                                   old_look_->ink(), ink)
                   : ink;
}

void SpacesView::UpdateDropHint() {
  title_->SetDropHint(browser_view_->browser_widget()->tab_drag_kind() ==
                          TabDragKind::kTab &&
                      !sidebar_->tab_strip_view()
                           ->GetController()
                           ->GetDragHandler()
                           .IsDraggingGroups() &&
                      spaces_->CountEssentials() == 0);
}

void SpacesView::SetIsHovered(bool is_hovered) {
  static_cast<Divider*>(sidebar_->tab_strip_view()->GetTabsSeparator())
      ->SetHasButton(is_hovered);
}

float SpacesView::GetInactiveStrength() const {
  // Colors and light behind it take away from the contrast.
  const auto get_strength = [](const std::optional<Backdrop>& backdrop) {
    return backdrop ? 0.7f : 0.4f;
  };
  return old_look_ ? std::lerp(get_strength(old_look_->backdrop()),
                               get_strength(backdrop_), fade_.value())
                   : get_strength(backdrop_);
}

bool SpacesView::HasIcons() const {
  return std::ranges::any_of(
      all(), [](const Space& space) { return !space.icon.empty(); });
}

bool SpacesView::HasRoomForAll() const {
  constexpr int kMinIconSpacing = 14;
  return !HasIcons() ||
         width() >= kMinIconSpacing * static_cast<int>(all().size());
}

int SpacesView::GetDotSpacing() const {
  if (!HasRoomForAll()) {
    return std::min(width(), kIconSpacing);
  }
  // They are in the middle, so what the button for new spaces takes on one side
  // is missing on the other, too. They move closer together when they don't
  // fit.
  const int room =
      all().size() == 1 ? width() : width() - 2 * GetAddButtonBounds().width();
  return std::clamp(room / static_cast<int>(all().size()), kDotSize + 1,
                    HasIcons() ? kIconSpacing : kDotSpacing);
}

gfx::Rect SpacesView::GetDotBounds(int index) const {
  const int spacing = GetDotSpacing();
  if (!HasRoomForAll()) {
    return gfx::Rect((width() - spacing) / 2, 0, spacing, height());
  }
  const int left = (width() - static_cast<int>(all().size()) * spacing) / 2;
  return GetMirroredRect(
      gfx::Rect(left + index * spacing, 0, spacing, height()));
}

gfx::Rect SpacesView::GetAddButtonBounds() const {
  gfx::Rect bounds = GetLocalBounds();
  bounds.Inset(gfx::Insets::VH(
      0,
      GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding)));
  if (all().size() == 1) {
    return bounds;
  }

  // There's no room for it while the sidebar is collapsed.
  if (width() < kMinTitleWidth) {
    return gfx::Rect();
  }
  bounds.set_x(bounds.right() - height());
  bounds.set_width(height());
  return bounds;
}

bool SpacesView::HasAddLabel() const {
  return all().size() == 1 && width() >= kMinTitleWidth;
}

int SpacesView::GetItemAt(const gfx::Point& point) const {
  if (GetMirroredRect(GetAddButtonBounds()).Contains(point)) {
    return kAddButton;
  }
  if (!HasRoomForAll()) {
    return IndexOf(spaces_->active());
  }
  for (int i = 0; all().size() > 1 && i < static_cast<int>(all().size()); ++i) {
    if (GetDotBounds(i).Contains(point)) {
      return i;
    }
  }
  return kNoItem;
}

void SpacesView::SetHoveredItem(int item) {
  if (hovered_item_ != item) {
    hovered_item_ = item;
    SchedulePaint();
  }
}

BEGIN_METADATA(SpacesView)
END_METADATA

}  // namespace loft
