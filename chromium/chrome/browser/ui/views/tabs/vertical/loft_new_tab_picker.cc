// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_new_tab_picker.h"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/thread_pool.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_image.h"
#include "chrome/browser/new_tab_page/prefs/ntp_pref_names.h"
#include "chrome/browser/ui/tabs/loft_spaces.h"
#include "chrome/browser/ui/tabs/loft_theme.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_new_tab.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_popover.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_scenery.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_scenery_data.h"
#include "components/prefs/pref_service.h"
#include "components/vector_icons/vector_icons.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkSamplingOptions.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/toggle_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/view_class_properties.h"

namespace loft {

namespace {

constexpr int kWidth = 264;
constexpr int kColumns = 3;
constexpr int kSpacing = 9;
// Leaves room for the outline of the selected tile.
constexpr int kMargin = 4;
constexpr gfx::Size kTileSize(
    (kWidth - 2 * kMargin - (kColumns - 1) * kSpacing) / kColumns,
    54);
constexpr float kCornerRadius = 7.0f;
// Pictures are painted larger than they are shown, which makes them smooth.
constexpr int kDetail = 4;
// What's below the tiles.
constexpr int kDetailsHeight = 76;

using PickCallback = base::RepeatingCallback<void(const std::u16string&)>;
using DescribeCallback =
    base::RepeatingCallback<void(std::u16string_view, std::u16string_view)>;
using ChangeCallback = base::RepeatingCallback<void(const NewTabLook&, bool)>;

// All landscapes, in the light of the theme. The first two tiles stand for the
// one that goes best with it, and for a plain page.
class SceneGrid : public views::View {
  METADATA_HEADER(SceneGrid, views::View)

 public:
  // `current` is null if new tabs show something else. `on_described` gets the
  // title and the artist of the painting that a landscape comes from, when the
  // user looks at one.
  SceneGrid(const std::u16string* current,
            const Scenery& automatic,
            const SkColor4f& plain_color,
            PickCallback on_picked,
            DescribeCallback on_described)
      : automatic_(automatic),
        plain_color_(plain_color),
        on_picked_(std::move(on_picked)),
        on_described_(std::move(on_described)),
        pictures_(GetScenes().size()) {
    if (!current) {
      selected_ = kNoTile;
    } else if (*current == kPlainNewTab) {
      selected_ = kPlain;
    } else if (!current->empty()) {
      const base::span<const Scene> scenes = GetScenes();
      const auto scene = std::ranges::find(scenes, *current, &Scene::name);
      if (scene != scenes.end()) {
        selected_ = kFirstScene + (scene - scenes.begin());
      }
    }
    SetPreferredSize(
        gfx::Size(kWidth, GetTileBounds(GetCount() - 1).bottom() + kMargin));
    SetFocusBehavior(FocusBehavior::ALWAYS);
    GetViewAccessibility().SetRole(ax::mojom::Role::kGrid);
    GetViewAccessibility().SetName(u"New tab page");

    const base::span<const uint8_t> data = GetSceneryData();
    for (size_t i = 0; i < pictures_.size(); ++i) {
      Scenery scenery = automatic_;
      scenery.scene = i;
      base::ThreadPool::PostTaskAndReplyWithResult(
          FROM_HERE, {base::TaskPriority::USER_BLOCKING},
          base::BindOnce(&PaintScenery, scenery,
                         gfx::ScaleToRoundedSize(kTileSize, kDetail), data),
          base::BindOnce(&SceneGrid::SetPicture, weak_factory_.GetWeakPtr(),
                         i));
    }
  }
  ~SceneGrid() override = default;

  void SetPlainColor(const SkColor4f& color) {
    plain_color_ = color;
    SchedulePaint();
  }

  // views::View:
  void AddedToWidget() override { Describe(); }

  void OnPaint(gfx::Canvas* canvas) override {
    views::View::OnPaint(canvas);
    const SkColor ink = GetColorProvider()->GetColor(ui::kColorSysOnSurface);
    for (int i = 0; i < GetCount(); ++i) {
      gfx::RectF bounds(GetTileBounds(i));
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(i == kPlain
                         ? plain_color_
                         : SkColor4f::FromColor(SkColorSetA(ink, 0x0D)));
      canvas->DrawRoundRect(bounds, kCornerRadius, flags);
      const cc::PaintImage picture =
          i == kPlain ? cc::PaintImage() : pictures_[GetScene(i)];
      if (picture) {
        gfx::ScopedCanvas scoped_canvas(canvas);
        canvas->ClipPath(SkPath::RRect(gfx::RectFToSkRect(bounds),
                                       kCornerRadius, kCornerRadius),
                         /*do_anti_alias=*/true);
        canvas->sk_canvas()->drawImageRect(
            picture, SkRect::MakeWH(picture.width(), picture.height()),
            gfx::RectFToSkRect(bounds),
            SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear),
            /*flags=*/nullptr, SkCanvas::kFast_SrcRectConstraint);
      }
      if (i == kPlain) {
        PaintPlainTile(canvas, SkColorSetA(ink, 0xD9));
      } else if (i == kAutomatic) {
        gfx::Rect label = GetTileBounds(i);
        label.Inset(gfx::Insets::VH((label.height() - 20) / 2, 5));
        flags.setColor(SkColorSetA(SK_ColorBLACK, 0x80));
        canvas->DrawRoundRect(gfx::RectF(label), 10.0f, flags);
        canvas->DrawStringRectWithFlags(u"Automatic", GetFontList(),
                                        SK_ColorWHITE, label,
                                        gfx::Canvas::TEXT_ALIGN_CENTER);
      }

      cc::PaintFlags outline;
      outline.setAntiAlias(true);
      outline.setStyle(cc::PaintFlags::kStroke_Style);
      if (i == selected_ || i == hovered_) {
        bounds.Outset(2.5f);
        outline.setStrokeWidth(1.5f);
        outline.setColor(SkColorSetA(ink, i == selected_ ? 0xCC : 0x59));
        canvas->DrawRoundRect(bounds, kCornerRadius + 2.5f, outline);
      } else if (i == kPlain) {
        // It can look the same as the popover.
        bounds.Inset(0.5f);
        outline.setColor(SkColorSetA(ink, 0x26));
        canvas->DrawRoundRect(bounds, kCornerRadius, outline);
      }
    }
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    const int tile = GetTileAt(event.location());
    if (event.IsOnlyLeftMouseButton() && tile != kNoTile) {
      RequestFocus();
      Select(tile);
    }
    return true;
  }
  void OnMouseMoved(const ui::MouseEvent& event) override {
    SetHovered(GetTileAt(event.location()));
  }
  void OnMouseExited(const ui::MouseEvent& event) override {
    SetHovered(kNoTile);
  }

  bool OnKeyPressed(const ui::KeyEvent& event) override {
    int offset = 0;
    switch (event.key_code()) {
      case ui::VKEY_LEFT:
        offset = -1;
        break;
      case ui::VKEY_RIGHT:
        offset = 1;
        break;
      case ui::VKEY_UP:
        offset = -kColumns;
        break;
      case ui::VKEY_DOWN:
        offset = kColumns;
        break;
      default:
        return false;
    }
    if (const int tile = selected_ + offset; tile >= 0 && tile < GetCount()) {
      Select(tile);
    }
    return true;
  }

  std::u16string GetRenderedTooltipText(const gfx::Point& p) const override {
    const int tile = GetTileAt(p);
    return tile < kFirstScene
               ? std::u16string()
               : std::u16string(GetScenes()[GetScene(tile)].name);
  }

 private:
  static constexpr int kNoTile = -1;
  static constexpr int kAutomatic = 0;
  static constexpr int kPlain = 1;
  static constexpr int kFirstScene = 2;

  static gfx::FontList GetFontList() {
    return views::Label::GetDefaultFontList().DeriveWithSizeDelta(-2);
  }

  static gfx::Rect GetTileBounds(int index) {
    return gfx::Rect(
        gfx::Point(
            kMargin + index % kColumns * (kTileSize.width() + kSpacing),
            kMargin + index / kColumns * (kTileSize.height() + kSpacing)),
        kTileSize);
  }

  // Paints the star, with the name below.
  static void PaintPlainTile(gfx::Canvas* canvas, SkColor color) {
    constexpr int kStarSize = 18;
    gfx::Rect star = GetTileBounds(kPlain);
    star.Inset(gfx::Insets::TLBR(8, (star.width() - kStarSize) / 2,
                                 star.height() - 8 - kStarSize, 0));
    {
      gfx::ScopedCanvas scoped_canvas(canvas);
      canvas->Translate(star.OffsetFromOrigin());
      gfx::PaintVectorIcon(canvas, vector_icons::kProductIcon, kStarSize,
                           color);
    }
    gfx::Rect label = GetTileBounds(kPlain);
    label.Inset(gfx::Insets().set_top(28).set_bottom(6));
    canvas->DrawStringRectWithFlags(u"Plain", GetFontList(), color, label,
                                    gfx::Canvas::TEXT_ALIGN_CENTER);
  }

  int GetCount() const { return kFirstScene + pictures_.size(); }

  // Returns the landscape on a tile other than the plain one.
  int GetScene(int tile) const {
    return tile == kAutomatic ? automatic_.scene : tile - kFirstScene;
  }

  int GetTileAt(const gfx::Point& point) const {
    for (int i = 0; i < GetCount(); ++i) {
      if (GetTileBounds(i).Contains(point)) {
        return i;
      }
    }
    return kNoTile;
  }

  void Select(int tile) {
    selected_ = tile;
    hovered_ = kNoTile;
    Describe();
    SchedulePaint();
    on_picked_.Run(tile == kAutomatic ? std::u16string()
                   : tile == kPlain
                       ? std::u16string(kPlainNewTab)
                       : std::u16string(GetScenes()[GetScene(tile)].name));
  }

  void SetHovered(int tile) {
    if (hovered_ != tile) {
      hovered_ = tile;
      Describe();
      SchedulePaint();
    }
  }

  void Describe() {
    const int tile = hovered_ == kNoTile ? selected_ : hovered_;
    if (tile == kNoTile) {
      on_described_.Run(u"Your own wallpaper", u"Pick something to replace it");
    } else if (tile == kPlain) {
      on_described_.Run(u"Plain", u"A color of the theme");
    } else {
      const Scene& scene = GetScenes()[GetScene(tile)];
      on_described_.Run(scene.title, scene.artist);
    }
  }

  void SetPicture(int scene, SkBitmap picture) {
    pictures_[scene] = cc::PaintImage::CreateFromBitmap(std::move(picture));
    SchedulePaint();
  }

  const Scenery automatic_;
  SkColor4f plain_color_;
  const PickCallback on_picked_;
  const DescribeCallback on_described_;
  std::vector<cc::PaintImage> pictures_;
  int selected_ = kAutomatic;
  int hovered_ = kNoTile;
  base::WeakPtrFactory<SceneGrid> weak_factory_{this};
};

BEGIN_METADATA(SceneGrid)
END_METADATA

// The colors for plain pages, with a ring around the current one. See
// Theme::GetPlainColors().
class ColorChart : public views::View {
  METADATA_HEADER(ColorChart, views::View)

 public:
  // `selected` must outlive this. `on_changed` gets whether the user is done.
  ColorChart(std::vector<SkColor4f> colors,
             int* selected,
             base::RepeatingCallback<void(bool)> on_changed)
      : colors_(std::move(colors)),
        selected_(selected),
        on_changed_(std::move(on_changed)) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    GetViewAccessibility().SetRole(ax::mojom::Role::kGrid);
    GetViewAccessibility().SetName(u"Color");
  }
  ~ColorChart() override = default;

  const SkColor4f& GetColor() const { return colors_[*selected_]; }

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    views::View::OnPaint(canvas);
    gfx::RectF bounds(GetChartBounds());
    cc::PaintFlags flags;
    {
      gfx::ScopedCanvas scoped_canvas(canvas);
      canvas->ClipPath(SkPath::RRect(gfx::RectFToSkRect(bounds), kCornerRadius,
                                     kCornerRadius),
                       /*do_anti_alias=*/true);
      for (size_t i = 0; i < colors_.size(); ++i) {
        flags.setColor(colors_[i]);
        canvas->DrawRect(GetCellBounds(i), flags);
      }
    }

    // The chart can start with the same color as the popover.
    const SkColor ink = GetColorProvider()->GetColor(ui::kColorSysOnSurface);
    cc::PaintFlags outline;
    outline.setAntiAlias(true);
    outline.setStyle(cc::PaintFlags::kStroke_Style);
    outline.setColor(SkColorSetA(ink, HasFocus() ? 0x99 : 0x26));
    bounds.Inset(0.5f);
    canvas->DrawRoundRect(bounds, kCornerRadius, outline);

    // It reaches into the colors next to it, so it's filled with its own.
    const gfx::PointF center =
        gfx::RectF(GetCellBounds(*selected_)).CenterPoint();
    flags.setAntiAlias(true);
    flags.setColor(GetColor());
    canvas->DrawCircle(center, 8.5f, flags);
    outline.setColor(ink);
    outline.setStrokeWidth(2.0f);
    canvas->DrawCircle(center, 8.5f, outline);
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (!event.IsOnlyLeftMouseButton()) {
      return false;
    }
    // The arrow keys go on from here.
    RequestFocus();
    SelectAt(event.location(), /*is_done=*/true);
    return true;
  }
  bool OnMouseDragged(const ui::MouseEvent& event) override {
    SelectAt(event.location(), /*is_done=*/false);
    return true;
  }
  void OnMouseReleased(const ui::MouseEvent& event) override {
    on_changed_.Run(/*is_done=*/true);
  }
  void OnMouseCaptureLost() override { on_changed_.Run(/*is_done=*/true); }

  void OnFocus() override {
    views::View::OnFocus();
    SchedulePaint();
  }
  void OnBlur() override {
    views::View::OnBlur();
    SchedulePaint();
  }

  bool OnKeyPressed(const ui::KeyEvent& event) override {
    const int hue = *selected_ / Theme::kPlainShades;
    const int shade = *selected_ % Theme::kPlainShades;
    switch (event.key_code()) {
      case ui::VKEY_LEFT:
        Select(hue, shade - 1, /*is_done=*/true);
        return true;
      case ui::VKEY_RIGHT:
        Select(hue, shade + 1, /*is_done=*/true);
        return true;
      case ui::VKEY_UP:
        Select(hue - 1, shade, /*is_done=*/true);
        return true;
      case ui::VKEY_DOWN:
        Select(hue + 1, shade, /*is_done=*/true);
        return true;
      default:
        return false;
    }
  }

 private:
  static constexpr gfx::Size kCellSize{
      (kWidth - 2 * kMargin) / Theme::kPlainShades, 17};

  static gfx::Rect GetChartBounds() {
    return gfx::Rect(kMargin,
                     kDetailsHeight - Theme::kPlainHues * kCellSize.height(),
                     Theme::kPlainShades * kCellSize.width(),
                     Theme::kPlainHues * kCellSize.height());
  }

  static gfx::Rect GetCellBounds(int index) {
    const gfx::Point origin = GetChartBounds().origin();
    return gfx::Rect(
        gfx::Point(
            origin.x() + index % Theme::kPlainShades * kCellSize.width(),
            origin.y() + index / Theme::kPlainShades * kCellSize.height()),
        kCellSize);
  }

  // Selects the closest color, so that the pointer can leave the chart during a
  // drag.
  void SelectAt(const gfx::Point& point, bool is_done) {
    const gfx::Vector2d offset = point - GetChartBounds().origin();
    Select(offset.y() / kCellSize.height(), offset.x() / kCellSize.width(),
           is_done);
  }

  void Select(int hue, int shade, bool is_done) {
    const int index =
        std::clamp(hue, 0, Theme::kPlainHues - 1) * Theme::kPlainShades +
        std::clamp(shade, 0, Theme::kPlainShades - 1);
    if (index != *selected_) {
      *selected_ = index;
      SchedulePaint();
      on_changed_.Run(is_done);
    }
  }

  const std::vector<SkColor4f> colors_;
  const raw_ptr<int> selected_;
  const base::RepeatingCallback<void(bool)> on_changed_;
};

BEGIN_METADATA(ColorChart)
END_METADATA

class NewTabPicker : public views::BoxLayoutView {
  METADATA_HEADER(NewTabPicker, views::BoxLayoutView)

 public:
  NewTabPicker(const Space& space,
               const Scenery& automatic,
               PrefService* prefs,
               std::unique_ptr<ExpandOnHoverLock> sidebar_lock,
               ChangeCallback on_changed)
      : prefs_(prefs),
        sidebar_lock_(std::move(sidebar_lock)),
        on_changed_(std::move(on_changed)),
        look_(space.new_tab),
        color_(ToOklab(automatic.tones.empty() ? SkColors::kGray
                                               : automatic.tones[1])) {
    SetOrientation(views::BoxLayout::Orientation::kVertical);
    const bool has_wallpaper = HasWallpaper(prefs);
    std::vector<SkColor4f> plain_colors =
        space.theme.GetPlainColors(automatic.is_dark);
    grid_ = AddChildView(std::make_unique<SceneGrid>(
        has_wallpaper ? nullptr : &space.new_tab.scene, automatic,
        plain_colors[look_.plain_color],
        base::BindRepeating(&NewTabPicker::OnPicked, base::Unretained(this)),
        base::BindRepeating(&NewTabPicker::Describe, base::Unretained(this))));

    // Either belongs to a landscape or to a plain page. The popover stays the
    // same when the user goes from one to the other.
    auto* const details = AddChildView(std::make_unique<views::View>());
    details->SetUseDefaultFillLayout(true);
    details->SetPreferredSize(gfx::Size(kWidth, kDetailsHeight));
    chart_ = details->AddChildView(std::make_unique<ColorChart>(
        std::move(plain_colors), &look_.plain_color,
        base::BindRepeating(&NewTabPicker::OnChanged, base::Unretained(this))));
    scene_details_ =
        details->AddChildView(std::make_unique<views::BoxLayoutView>());
    scene_details_->SetOrientation(views::BoxLayout::Orientation::kVertical);
    ShowDetails(!has_wallpaper && look_.scene == kPlainNewTab);

    const auto add_label = [this]() {
      auto* const label =
          scene_details_->AddChildView(std::make_unique<views::Label>());
      label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      label->SetProperty(views::kMarginsKey, gfx::Insets::VH(0, kMargin));
      // The popover stays the same when the text changes.
      label->SetPreferredSize(gfx::Size(kWidth - 2 * kMargin, 18));
      return label;
    };
    title_ = add_label();
    title_->SetProperty(views::kMarginsKey,
                        gfx::Insets::TLBR(6, kMargin, 0, kMargin));
    artist_ = add_label();
    artist_->SetEnabledColor(ui::kColorSysOnSurfaceSubtle);
    artist_->SetFontList(
        views::Label::GetDefaultFontList().DeriveWithSizeDelta(-1));

    dimmer_ = scene_details_->AddChildView(std::make_unique<Slider>(
        u"Darken", &look_.dimming,
        base::BindRepeating(&NewTabPicker::OnChanged, base::Unretained(this)),
        base::BindRepeating(&NewTabPicker::GetColors, base::Unretained(this))));
    dimmer_->SetProperty(views::kMarginsKey,
                         gfx::Insets::TLBR(10, kMargin, 0, 0));
    dimmer_->SetEnabled(!has_wallpaper);

    auto* const row = AddChildView(std::make_unique<views::BoxLayoutView>());
    row->SetProperty(views::kMarginsKey,
                     gfx::Insets::TLBR(8, kMargin, 0, kMargin));
    row->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    row->AddChildView(std::make_unique<views::Label>(u"Show shortcuts"))
        ->SetFontList(
            views::Label::GetDefaultFontList().DeriveWithSizeDelta(-1));
    row->SetFlexForView(row->AddChildView(std::make_unique<views::View>()), 1);
    shortcuts_ = row->AddChildView(
        std::make_unique<views::ToggleButton>(base::BindRepeating(
            &NewTabPicker::OnShortcutsToggled, base::Unretained(this))));
    shortcuts_->GetViewAccessibility().SetName(u"Show shortcuts");
    shortcuts_->SetIsOn(prefs_->GetBoolean(ntp_prefs::kNtpShortcutsVisible));
  }
  ~NewTabPicker() override = default;

 private:
  void Describe(std::u16string_view title, std::u16string_view artist) {
    title_->SetText(title);
    artist_->SetText(artist);
  }

  void ShowDetails(bool is_plain) {
    chart_->SetVisible(is_plain);
    scene_details_->SetVisible(!is_plain);
  }

  void OnPicked(const std::u16string& scene) {
    look_.scene = scene;
    dimmer_->SetEnabled(true);
    ShowDetails(scene == kPlainNewTab);
    OnChanged(/*is_done=*/true);
  }

  void OnChanged(bool is_done) {
    grid_->SetPlainColor(chart_->GetColor());
    on_changed_.Run(look_, is_done);
  }

  void OnShortcutsToggled() {
    prefs_->SetBoolean(ntp_prefs::kNtpShortcutsVisible, shortcuts_->GetIsOn());
  }

  std::vector<SkColor4f> GetColors() const {
    return {FromOklab({0.75f, color_.y, color_.z, 1.0f}),
            FromOklab({0.18f, color_.y / 2.0f, color_.z / 2.0f, 1.0f})};
  }

  const raw_ptr<PrefService> prefs_;
  const std::unique_ptr<ExpandOnHoverLock> sidebar_lock_;
  const ChangeCallback on_changed_;
  NewTabLook look_;
  // One of the theme, in Oklab.
  const SkV4 color_;
  raw_ptr<SceneGrid> grid_;
  raw_ptr<ColorChart> chart_;
  raw_ptr<views::BoxLayoutView> scene_details_;
  raw_ptr<views::Label> title_;
  raw_ptr<views::Label> artist_;
  raw_ptr<Slider> dimmer_;
  raw_ptr<views::ToggleButton> shortcuts_;
};

BEGIN_METADATA(NewTabPicker)
END_METADATA

}  // namespace

std::unique_ptr<views::View> CreateNewTabPicker(
    const Space& space,
    const Scenery& automatic,
    PrefService* prefs,
    std::unique_ptr<ExpandOnHoverLock> sidebar_lock,
    ChangeCallback on_changed) {
  return std::make_unique<NewTabPicker>(
      space, automatic, prefs, std::move(sidebar_lock), std::move(on_changed));
}

}  // namespace loft
