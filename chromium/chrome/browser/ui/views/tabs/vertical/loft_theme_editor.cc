// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_theme_editor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/numerics/safe_conversions.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "cc/paint/path_effect.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/ui/tabs/loft_theme.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_popover.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/color/color_provider_key.h"
#include "ui/events/event.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/widget/widget.h"

namespace loft {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr int kWidth = 264;

// Called when something in the theme was changed.
using ChangeCallback = Knob::ChangeCallback;

// The first one of these stands for no color.
constexpr auto kSingleColors =
    std::to_array<SkColor>({0, 0xC07A98, 0xD37B8B, 0xC1575C, 0xD87249, 0xE3AC38,
                            0x3EB489, 0x4691C3, 0x7873AF, 0x8E8E93});
constexpr size_t kDefaultColor = 7;

struct Look {
  const char16_t* name;
  bool is_dark;
  std::array<SkColor, Theme::kMaxColors> colors;
  // Where they start.
  float angle;
  float drift;
  // The rays of light. Without this, there are none.
  int arrangement;
};
constexpr auto kLooks = std::to_array<Look>({
    {u"Midnight", true, {0x141A33, 0x222C58, 0x3E4F8C}, 0.95f, 0.2f, 0},
    {u"Pine", true, {0x10241F, 0x1C4035, 0x3A6B55}, 0.04f, 0.25f, 0},
    {u"Plum", true, {0x24162E, 0x40294F, 0x6F4872}, 0.96f, 0.25f, 0},
    {u"Cocoa", true, {0x241912, 0x432E21, 0x74523A}, 0.05f, 0.2f, 0},
    {u"Graphite", true, {0x191A1D, 0x292B31, 0x454A54}, 0.95f, 0.0f, 0},
    {u"Lagoon", true, {0x0C2230, 0x15465A, 0x3A7A74}, 0.92f, 0.4f, 0},
    {u"Nightfall", true, {0x1B1C42, 0x4A2C5C, 0x94525A}, 0.02f, 0.3f, 0},
    {u"Aurora", true, {0x14304A, 0x1C5150, 0x55703F}, 0.9f, 0.5f, 0},
    {u"Wine", true, {0x281020, 0x521D34, 0x8A3B45}, 0.06f, 0.2f, 0},
    {u"Olive", true, {0x1D2113, 0x3A4020, 0x6E6635}, 0.94f, 0.3f, 0},
    {u"Tide", true, {0x0D262C, 0x27495A, 0x587784}, 0.908f, 0.25f, 5},
    {u"Cedar", true, {0x24180D, 0x4F3522, 0x8A6C4E}, 0.953f, 0.2f, 12},
    {u"Heather", true, {0x1A1D28, 0x3B3A52, 0x6E6884}, 0.953f, 0.35f, 10},
    {u"Dusk", true, {0x18142E, 0x452D57, 0x985E62}, 0.922f, 0.3f, 2},
    {u"Ember", true, {0x210C10, 0x592420, 0xA55F3B}, 0.917f, 0.2f, 8},
    {u"Linen", false, {0xE9DCCD, 0xF2E9DE, 0xF9F5EF}, 0.55f, 0.3f, 0},
    {u"Mist", false, {0xCBDAE6, 0xDFE8F0, 0xF1F5F8}, 0.45f, 0.3f, 0},
    {u"Mint", false, {0xC8E4D6, 0xD8EAE8, 0xDCE6F4}, 0.05f, 0.2f, 0},
    {u"Blossom", false, {0xEDCBD0, 0xF2DCDA, 0xF9F0EB}, 0.944f, 0.3f, 10},
    {u"Sage", false, {0xC6D5BD, 0xDBE5D2, 0xF1F5EA}, 0.917f, 0.3f, 12},
});

Theme ToTheme(const Look& look) {
  const bool has_rays = look.arrangement != 0;
  Theme theme = {
      // Exactly the colors above.
      .brightness = look.is_dark ? 0.6f : 0.5f,
      .strength = 1.0f,
      .grain = has_rays ? 0.35f : 0.25f,
      .light = has_rays ? 0.7f : 0.0f,
      .light_size = 0.42f,
      .light_angle = look.angle,
      .drift = look.drift,
      .arrangement = look.arrangement,
      .scheme = look.is_dark ? Theme::Scheme::kDark : Theme::Scheme::kLight};
  for (const SkColor color : look.colors) {
    theme.colors.push_back(SkColorSetA(color, SK_AlphaOPAQUE));
  }
  return theme;
}

SkColor GetInk(const views::View& view, SkAlpha alpha) {
  return SkColorSetA(view.GetColorProvider()->GetColor(ui::kColorSysOnSurface),
                     alpha);
}

cc::PaintFlags GetFillFlags(SkColor color) {
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(color);
  return flags;
}

// Paints a handle that shows a color.
void PaintColorHandle(gfx::Canvas* canvas,
                      const gfx::PointF& center,
                      float radius,
                      float border,
                      const color_utils::HSL& color) {
  gfx::RectF bounds(center, gfx::SizeF());
  bounds.Outset(radius);
  PaintHandle(canvas, bounds);
  canvas->DrawCircle(
      center, radius - border,
      GetFillFlags(color_utils::HSLToSkColor(color, SK_AlphaOPAQUE)));
}

// A color wheel with a dot for each color. The hue is the direction from the
// middle, and the saturation the distance. A bar at the side sets the lightness
// of the color that was touched last. The dots can be on top of each other, so
// the colors are at the bottom as well.
class ColorPad : public views::View {
  METADATA_HEADER(ColorPad, views::View)

 public:
  ColorPad(Theme* theme, ChangeCallback on_changed)
      : theme_(theme), on_changed_(std::move(on_changed)) {
    SetPreferredSize(gfx::Size(kWidth, 204));
    SetFocusBehavior(FocusBehavior::ALWAYS);
    GetViewAccessibility().SetRole(ax::mojom::Role::kGroup);
    GetViewAccessibility().SetName(u"Colors");

    schemes_ = AddChildView(std::make_unique<Segments>(
        std::vector<Segments::Option>{{u"Like the browser", "sparkles"},
                                      {u"Light", "sun"},
                                      {u"Dark", "moon"}},
        0, base::BindRepeating(&ColorPad::SetScheme, base::Unretained(this))));
    remove_button_ =
        AddButton(kRemoveIcon, u"Remove color", &ColorPad::RemoveColor);
    add_button_ = AddButton(kAddIcon, u"Add color", &ColorPad::AddColor);
    shuffle_button_ =
        AddButton(kAutorenewIcon, u"Shuffle the light", &ColorPad::Shuffle);
    ReadTheme();
  }
  ~ColorPad() override = default;

  // Called after the theme was changed from outside.
  void ReadTheme() {
    dots_.clear();
    for (const SkColor color : theme_->colors) {
      color_utils::SkColorToHSL(color, &dots_.emplace_back());
    }
    selected_ = 0;
    schemes_->SetSelected(static_cast<int>(theme_->scheme));
    Update();
  }

  void Update() {
    remove_button_->SetEnabled(!dots_.empty());
    add_button_->SetEnabled(dots_.size() < Theme::kMaxColors);
    shuffle_button_->SetEnabled(theme_->light > 0.0f);
    SchedulePaint();
  }

  // views::View:
  void Layout(PassKey) override {
    LayoutSuperclass<views::View>(this);
    gfx::Rect top = GetLocalBounds();
    top.Inset(kMargin);
    top.ClampToCenteredSize(schemes_->GetPreferredSize());
    top.set_y(kMargin);
    schemes_->SetBoundsRect(top);

    gfx::Rect button(width() - kMargin - kButtonSize,
                     height() - kMargin - kButtonSize, kButtonSize,
                     kButtonSize);
    for (views::View* view : {shuffle_button_, add_button_, remove_button_}) {
      view->SetBoundsRect(button);
      button.Offset(-kButtonSize - 4, 0);
    }
  }

  void OnPaint(gfx::Canvas* canvas) override {
    views::View::OnPaint(canvas);
    canvas->DrawRoundRect(gfx::RectF(GetLocalBounds()), 10.0f,
                          GetFillFlags(GetInk(*this, 0x0D)));

    // Each line of the grid is a row of points.
    constexpr float kPoints[] = {0.01f, kGridStep};
    cc::PaintFlags grid = GetFillFlags(GetInk(*this, 0x1F));
    grid.setStyle(cc::PaintFlags::kStroke_Style);
    grid.setStrokeCap(cc::PaintFlags::kRound_Cap);
    grid.setStrokeWidth(1.5f);
    grid.setPathEffect(
        cc::PathEffect::MakeDash(kPoints, std::size(kPoints), 0.0f));
    for (float y = kGridStep; y < height(); y += kGridStep) {
      canvas->DrawLine(gfx::PointF(kGridStep, y),
                       gfx::PointF(width() - kGridStep + 1.0f, y), grid);
    }

    if (dots_.empty()) {
      return;
    }
    const auto paint_dot = [&](int index, const gfx::PointF& center,
                               float radius, float border) {
      PaintColorHandle(canvas, center, radius, border, dots_[index]);
      if (index == selected_ && dots_.size() > 1) {
        cc::PaintFlags ring = GetFillFlags(GetInk(*this, 0x99));
        ring.setStyle(cc::PaintFlags::kStroke_Style);
        ring.setStrokeWidth(1.5f);
        canvas->DrawCircle(center, radius + 3.0f, ring);
      }
    };
    for (int i = static_cast<int>(dots_.size()) - 1; i >= 0; --i) {
      if (i != selected_) {
        paint_dot(i, GetCenter(i), GetRadius(i), /*border=*/3.0f);
      }
    }
    paint_dot(selected_, GetCenter(selected_), GetRadius(selected_),
              /*border=*/3.0f);
    for (size_t i = 0; i < dots_.size(); ++i) {
      paint_dot(i, GetSwatchBounds(i).CenterPoint(), /*radius=*/8.0f,
                /*border=*/2.0f);
    }
    PaintLightnessBar(canvas);
  }

  ui::Cursor GetCursor(const ui::MouseEvent& event) override {
    return GetDotAt(event.location_f()) == kNoDot
               ? ui::Cursor()
               : ui::mojom::CursorType::kHand;
  }

  std::u16string GetRenderedTooltipText(const gfx::Point& p) const override {
    return IsOnBar(gfx::PointF(p)) ? u"Lightness of this color"
                                   : std::u16string();
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (!event.IsOnlyLeftMouseButton()) {
      return false;
    }

    const gfx::PointF point = event.location_f();
    grab_offset_ = gfx::Vector2dF();
    is_on_bar_ = IsOnBar(point);
    if (is_on_bar_) {
      SetLightnessAt(point, /*is_done=*/false);
      return true;
    }
    if (const int dot = GetDotAt(point); dot != kNoDot) {
      selected_ = dot;
      grab_offset_ = GetCenter(dot) - point;
      SchedulePaint();
      return true;
    }
    // The first color comes to the pointer.
    if (dots_.empty()) {
      dots_.push_back({0.0, 0.0, kLightness});
    }
    selected_ = 0;
    Move(point, /*is_done=*/false);
    return true;
  }
  bool OnMouseDragged(const ui::MouseEvent& event) override {
    if (is_on_bar_) {
      SetLightnessAt(event.location_f(), /*is_done=*/false);
    } else {
      Move(event.location_f() + grab_offset_, /*is_done=*/false);
    }
    return true;
  }
  void OnMouseReleased(const ui::MouseEvent& event) override {
    on_changed_.Run(/*is_done=*/true);
  }
  void OnMouseCaptureLost() override { on_changed_.Run(/*is_done=*/true); }

  bool OnKeyPressed(const ui::KeyEvent& event) override {
    gfx::Vector2dF step;
    switch (event.key_code()) {
      case ui::VKEY_LEFT:
        step.set_x(-kKeyStep);
        break;
      case ui::VKEY_RIGHT:
        step.set_x(kKeyStep);
        break;
      case ui::VKEY_UP:
        step.set_y(-kKeyStep);
        break;
      case ui::VKEY_DOWN:
        step.set_y(kKeyStep);
        break;
      default:
        return false;
    }
    if (dots_.empty()) {
      return false;
    }
    Move(GetCenter(selected_) + step, /*is_done=*/true);
    return true;
  }

 private:
  static constexpr float kGridStep = 8.0f;
  static constexpr int kMargin = 6;
  static constexpr int kButtonSize = 24;
  static constexpr float kBarWidth = 8.0f;
  static constexpr float kKeyStep = 4.0f;
  static constexpr int kNoDot = -1;
  static constexpr double kLightness = 0.6;
  // Each color that is added is this much further around the wheel.
  static constexpr double kHueStep = 0.2;

  views::ImageButton* AddButton(const gfx::VectorIcon& icon,
                                const std::u16string& name,
                                void (ColorPad::*callback)()) {
    auto* const button =
        AddChildView(views::CreateVectorImageButtonWithNativeTheme(
            base::BindRepeating(callback, base::Unretained(this)), icon, 16));
    button->GetViewAccessibility().SetName(name);
    button->SetTooltipText(name);
    return button;
  }

  float GetRadius(int index) const { return index == 0 ? 17.0f : 10.0f; }

  // The colors at the bottom.
  gfx::RectF GetSwatchBounds(int index) const {
    return gfx::RectF(kMargin + index * (kButtonSize + 2.0f),
                      height() - kMargin - kButtonSize, kButtonSize,
                      kButtonSize);
  }

  // The wheel is stretched to the size of this view, but the dots stay clear of
  // its edges, the buttons and the bar.
  gfx::RectF GetWheelBounds() const {
    gfx::RectF bounds(GetLocalBounds());
    bounds.Inset(gfx::InsetsF::TLBR(52.0f, 26.0f, 50.0f, 46.0f));
    return bounds;
  }

  bool IsOnBar(const gfx::PointF& point) const {
    return !dots_.empty() && point.x() >= GetBarBounds().x() - 6.0f;
  }

  gfx::PointF GetCenter(int index) const {
    const float angle = dots_[index].h * 2.0f * kPi;
    const float distance = dots_[index].s / 2.0f;
    const gfx::RectF wheel = GetWheelBounds();
    return wheel.CenterPoint() +
           gfx::Vector2dF(std::cos(angle) * distance * wheel.width(),
                          std::sin(angle) * distance * wheel.height());
  }

  int GetDotAt(const gfx::PointF& point) const {
    for (size_t i = 0; i < dots_.size(); ++i) {
      if (GetSwatchBounds(i).Contains(point) ||
          (point - GetCenter(i)).Length() <= GetRadius(i) + 2.0f) {
        return i;
      }
    }
    return kNoDot;
  }

  // Moves the selected dot. The others follow the first one around the wheel,
  // which keeps the colors in harmony.
  void Move(const gfx::PointF& point, bool is_done) {
    const gfx::RectF wheel = GetWheelBounds();
    const gfx::Vector2dF offset = point - wheel.CenterPoint();
    const double x = offset.x() * 2.0 / wheel.width();
    const double y = offset.y() * 2.0 / wheel.height();
    const double hue = Wrap(std::atan2(y, x) / (2.0 * kPi));
    const double turn = hue - dots_[selected_].h;
    dots_[selected_].h = hue;
    dots_[selected_].s = std::min(std::hypot(x, y), 1.0);
    if (selected_ == 0) {
      for (color_utils::HSL& dot : base::span(dots_).subspan<1>()) {
        dot.h = Wrap(dot.h + turn);
      }
    }
    WriteColors(is_done);
  }

  static double Wrap(double hue) { return hue - std::floor(hue); }

  gfx::RectF GetBarBounds() const {
    return gfx::RectF(width() - 14.0f - kBarWidth, 40.0f, kBarWidth,
                      height() - 80.0f);
  }

  void PaintLightnessBar(gfx::Canvas* canvas) {
    const gfx::RectF bar = GetBarBounds();
    color_utils::HSL color = dots_[selected_];
    std::vector<SkColor4f> stops;
    for (const double lightness : {1.0, 0.75, 0.5, 0.25, 0.0}) {
      color.l = lightness;
      stops.push_back(SkColor4f::FromColor(
          color_utils::HSLToSkColor(color, SK_AlphaOPAQUE)));
    }
    const SkPoint ends[] = {{0.0f, bar.y()}, {0.0f, bar.bottom()}};
    cc::PaintFlags flags = GetFillFlags(SK_ColorBLACK);
    flags.setShader(cc::PaintShader::MakeLinearGradient(
        ends, stops.data(), nullptr, stops.size(), SkTileMode::kClamp));
    canvas->DrawRoundRect(bar, kBarWidth / 2.0f, flags);

    const gfx::PointF handle(bar.CenterPoint().x(),
                             bar.bottom() - dots_[selected_].l * bar.height());
    PaintColorHandle(canvas, handle, /*radius=*/7.0f, /*border=*/2.0f,
                     dots_[selected_]);
  }

  void SetLightnessAt(const gfx::PointF& point, bool is_done) {
    const gfx::RectF bar = GetBarBounds();
    dots_[selected_].l =
        std::clamp((bar.bottom() - point.y()) / bar.height(), 0.0f, 1.0f);
    WriteColors(is_done);
  }

  void AddColor() {
    if (dots_.empty()) {
      color_utils::SkColorToHSL(kSingleColors[kDefaultColor],
                                &dots_.emplace_back());
    } else {
      dots_.push_back(dots_.back());
      dots_.back().h = Wrap(dots_.back().h + kHueStep);
    }
    selected_ = dots_.size() - 1;
    WriteColors(/*is_done=*/true);
  }

  void RemoveColor() {
    dots_.pop_back();
    selected_ = 0;
    WriteColors(/*is_done=*/true);
  }

  void Shuffle() {
    theme_->arrangement = (theme_->arrangement + 1) % Theme::kArrangements;
    on_changed_.Run(/*is_done=*/true);
  }

  void SetScheme(int scheme) {
    theme_->scheme = static_cast<Theme::Scheme>(scheme);
    on_changed_.Run(/*is_done=*/true);
  }

  void WriteColors(bool is_done) {
    theme_->colors.clear();
    for (const color_utils::HSL& dot : dots_) {
      theme_->colors.push_back(color_utils::HSLToSkColor(dot, SK_AlphaOPAQUE));
    }
    on_changed_.Run(is_done);
  }

  const raw_ptr<Theme> theme_;
  const ChangeCallback on_changed_;
  raw_ptr<Segments> schemes_;
  raw_ptr<views::ImageButton> remove_button_;
  raw_ptr<views::ImageButton> add_button_;
  raw_ptr<views::ImageButton> shuffle_button_;
  // Kept apart from the colors of the theme, because grey has no hue.
  std::vector<color_utils::HSL> dots_;
  int selected_ = 0;
  bool is_on_bar_ = false;
  gfx::Vector2dF grab_offset_;
};

BEGIN_METADATA(ColorPad)
END_METADATA

// A row of single colors, and whole themes below.
class Presets : public views::View {
  METADATA_HEADER(Presets, views::View)

 public:
  Presets(Theme* theme, ChangeCallback on_changed)
      : theme_(theme), on_changed_(std::move(on_changed)) {
    SetPreferredSize(
        gfx::Size(kWidth, GetLookBounds(std::size(kLooks) - 1).bottom() + 4));
    GetViewAccessibility().SetRole(ax::mojom::Role::kGroup);
    GetViewAccessibility().SetName(u"Presets");
  }
  ~Presets() override = default;

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    views::View::OnPaint(canvas);
    cc::PaintFlags outline = GetFillFlags(GetInk(*this, 0x73));
    outline.setStyle(cc::PaintFlags::kStroke_Style);
    outline.setStrokeWidth(1.5f);
    cc::PaintFlags selection = outline;
    selection.setColor(GetInk(*this, 0xCC));

    for (size_t i = 0; i < std::size(kSingleColors); ++i) {
      const gfx::PointF center =
          gfx::RectF(GetSingleColorBounds(i)).CenterPoint();
      const std::vector<SkColor> colors = GetSingleColor(i);
      if (colors.empty()) {
        canvas->DrawCircle(center, 8.25f, outline);
        const gfx::Vector2dF slash(6.0f, -6.0f);
        canvas->DrawLine(center - slash, center + slash, outline);
      } else {
        canvas->DrawCircle(center, 9.0f, GetFillFlags(colors.front()));
      }
      if (colors == theme_->colors) {
        canvas->DrawCircle(center, 11.5f, selection);
      }
    }

    for (size_t i = 0; i < std::size(kLooks); ++i) {
      gfx::RectF bounds(GetLookBounds(i));
      const Theme theme = ToTheme(kLooks[i]);
      canvas->DrawRoundRect(
          bounds, 7.0f,
          Backdrop(theme, kLooks[i].is_dark)
              .GetFlags(bounds, canvas->image_scale(), /*zoom=*/0.15f));
      if (theme == *theme_) {
        bounds.Outset(2.5f);
        canvas->DrawRoundRect(bounds, 9.5f, selection);
      }
    }
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (!event.IsOnlyLeftMouseButton()) {
      return true;
    }
    for (size_t i = 0; i < std::size(kSingleColors); ++i) {
      if (GetSingleColorBounds(i).Contains(event.location())) {
        theme_->colors = GetSingleColor(i);
        on_changed_.Run(/*is_done=*/true);
        return true;
      }
    }
    for (size_t i = 0; i < std::size(kLooks); ++i) {
      if (GetLookBounds(i).Contains(event.location())) {
        *theme_ = ToTheme(kLooks[i]);
        on_changed_.Run(/*is_done=*/true);
        return true;
      }
    }
    return true;
  }

  std::u16string GetRenderedTooltipText(const gfx::Point& p) const override {
    if (GetSingleColorBounds(0).Contains(p)) {
      return u"No color";
    }
    for (size_t i = 0; i < std::size(kLooks); ++i) {
      if (GetLookBounds(i).Contains(p)) {
        return kLooks[i].name;
      }
    }
    return std::u16string();
  }

 private:
  static constexpr int kColorSize = 24;
  static constexpr int kLooksPerRow = 5;
  static constexpr int kLookSpacing = 8;

  static std::vector<SkColor> GetSingleColor(size_t index) {
    return index == 0 ? std::vector<SkColor>()
                      : std::vector<SkColor>{
                            SkColorSetA(kSingleColors[index], SK_AlphaOPAQUE)};
  }

  static gfx::Rect GetSingleColorBounds(int index) {
    constexpr int kLast = std::size(kSingleColors) - 1;
    return gfx::Rect(index * (kWidth - kColorSize) / kLast, 0, kColorSize,
                     kColorSize);
  }

  static gfx::Rect GetLookBounds(int index) {
    // Leaves room for the outline of the selected one.
    constexpr int kMargin = 3;
    constexpr int kLookWidth =
        (kWidth - 2 * kMargin - (kLooksPerRow - 1) * kLookSpacing) /
        kLooksPerRow;
    constexpr int kLookHeight = 30;
    return gfx::Rect(
        kMargin + index % kLooksPerRow * (kLookWidth + kLookSpacing),
        kColorSize + 10 + index / kLooksPerRow * (kLookHeight + kLookSpacing),
        kLookWidth, kLookHeight);
  }

  const raw_ptr<Theme> theme_;
  const ChangeCallback on_changed_;
};

BEGIN_METADATA(Presets)
END_METADATA

// A dial with its name below. It either shows an amount or a direction.
class Dial : public Knob {
  METADATA_HEADER(Dial, Knob)

 public:
  Dial(const std::u16string& name,
       const std::u16string& description,
       bool is_direction,
       float* value,
       ChangeCallback on_changed)
      : Knob(name, value, std::move(on_changed)),
        description_(description),
        is_direction_(is_direction) {
    SetPreferredSize(gfx::Size(kDiameter, kDiameter + 18));
    GetViewAccessibility().SetDescription(description);
  }
  ~Dial() override = default;

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    views::View::OnPaint(canvas);
    const float opacity = GetEnabled() ? 1.0f : 0.4f;
    const auto get_flags = [&](float alpha) {
      return GetFillFlags(GetInk(*this, base::ClampRound(alpha * opacity)));
    };

    const gfx::PointF center = GetDialCenter();
    canvas->DrawCircle(center, 12.0f, get_flags(0x1A));
    for (int i = 0; i < kTicks; ++i) {
      const float angle = i * 2.0f * kPi / kTicks;
      const bool is_lit = !is_direction_ && i < value() * kTicks;
      canvas->DrawCircle(
          center + gfx::Vector2dF(std::sin(angle) * kTickDistance,
                                  -std::cos(angle) * kTickDistance),
          is_lit ? 1.5f : 1.1f, get_flags(is_lit ? 0xD9 : 0x59));
    }

    if (GetEnabled()) {
      canvas->Save();
      gfx::Transform transform;
      transform.Translate(center.OffsetFromOrigin());
      transform.Rotate(value() * 360.0);
      canvas->Transform(transform);
      canvas->DrawRoundRect(
          gfx::RectF(-2.0f, -kTickDistance - 3.5f, 4.0f, 8.0f), 2.0f,
          get_flags(0xFF));
      canvas->Restore();
    }

    canvas->DrawStringRectWithFlags(
        name(), views::Label::GetDefaultFontList().DeriveWithSizeDelta(-2),
        GetInk(*this, base::ClampRound(0xB3 * opacity)),
        gfx::Rect(-10, kDiameter, width() + 20, height() - kDiameter),
        gfx::Canvas::TEXT_ALIGN_CENTER);
  }

  std::u16string GetRenderedTooltipText(const gfx::Point& p) const override {
    return description_;
  }

 private:
  static constexpr int kDiameter = 44;
  static constexpr int kTicks = 16;
  static constexpr float kTickDistance = 18.0f;

  gfx::PointF GetDialCenter() const {
    return gfx::PointF(width() / 2.0f, kDiameter / 2.0f);
  }

  // Knob:
  float GetValueAt(const gfx::PointF& point, bool is_dragging) override {
    const gfx::Vector2dF arm = point - GetDialCenter();
    float turn = std::atan2(arm.x(), -arm.y()) / (2.0f * kPi);
    turn -= std::floor(turn);
    // An amount doesn't start over when it goes past the top.
    if (!is_direction_ && is_dragging && std::abs(turn - value()) > 0.5f) {
      return std::round(value());
    }
    return turn;
  }

  const std::u16string description_;
  const bool is_direction_;
};

BEGIN_METADATA(Dial)
END_METADATA

class ThemeEditor : public views::BoxLayoutView {
  METADATA_HEADER(ThemeEditor, views::BoxLayoutView)

 public:
  ThemeEditor(const Theme& theme,
              std::unique_ptr<ExpandOnHoverLock> sidebar_lock,
              base::RepeatingCallback<void(const Theme&, bool)> on_changed)
      : theme_(theme),
        sidebar_lock_(std::move(sidebar_lock)),
        on_changed_(std::move(on_changed)) {
    SetOrientation(views::BoxLayout::Orientation::kVertical);
    SetBetweenChildSpacing(10);
    const ChangeCallback on_value_changed =
        base::BindRepeating(&ThemeEditor::OnChanged, base::Unretained(this));
    pad_ = AddChildView(std::make_unique<ColorPad>(&theme_, on_value_changed));
    AddChildView(std::make_unique<Presets>(
        &theme_, base::BindRepeating(&ThemeEditor::OnPresetPicked,
                                     base::Unretained(this))));

    auto* const sliders =
        AddChildView(std::make_unique<views::BoxLayoutView>());
    sliders->SetOrientation(views::BoxLayout::Orientation::kVertical);
    sliders->SetBetweenChildSpacing(2);
    const auto add_slider = [&](const std::u16string& name,
                                float Theme::* value) {
      knobs_.push_back(sliders->AddChildView(std::make_unique<Slider>(
          name, &(theme_.*value), on_value_changed,
          base::BindRepeating(&ThemeEditor::GetColors, base::Unretained(this),
                              value))));
    };
    add_slider(u"Brightness", &Theme::brightness);
    add_slider(u"Color", &Theme::strength);

    auto* const row = AddChildView(std::make_unique<views::BoxLayoutView>());
    row->SetBetweenChildSpacing(11);
    const auto add_dial = [&](const std::u16string& name,
                              const std::u16string& description, float* value) {
      knobs_.push_back(row->AddChildView(std::make_unique<Dial>(
          name, description, value == &theme_.light_angle, value,
          on_value_changed)));
      return knobs_.back();
    };
    add_dial(u"Angle", u"Where the colors start and the light comes from",
             &theme_.light_angle);
    add_dial(u"Light", u"How strong the rays of light are", &theme_.light);
    size_dial_ =
        add_dial(u"Size", u"How large the rays are", &theme_.light_size);
    add_dial(u"Drift", u"How far the colors drift apart", &theme_.drift);
    add_dial(u"Grain", u"Specks like on film", &theme_.grain);
    Update();
  }
  ~ThemeEditor() override = default;

 private:
  // Returns what the color in the middle of the window would be like for each
  // `value`.
  std::vector<SkColor4f> GetColors(float Theme::* value) const {
    const bool is_dark =
        GetWidget()->GetColorMode() == ui::ColorProviderKey::ColorMode::kDark;
    std::vector<SkColor4f> colors;
    for (int i = 0; i <= 8; ++i) {
      Theme theme = theme_;
      theme.*value = i / 8.0f;
      colors.push_back(Backdrop(theme, is_dark).GetMiddleColor());
    }
    return colors;
  }

  void OnPresetPicked(bool is_done) {
    pad_->ReadTheme();
    OnChanged(is_done);
  }

  void OnChanged(bool is_done) {
    Update();
    on_changed_.Run(theme_, is_done);
  }

  void Update() {
    for (Knob* const knob : knobs_) {
      knob->SetEnabled(!theme_.colors.empty());
    }
    size_dial_->SetEnabled(!theme_.colors.empty() && theme_.light > 0.0f);
    pad_->Update();
    // Including everything in it.
    SchedulePaint();
  }

  Theme theme_;
  const std::unique_ptr<ExpandOnHoverLock> sidebar_lock_;
  const base::RepeatingCallback<void(const Theme&, bool)> on_changed_;
  raw_ptr<ColorPad> pad_;
  std::vector<raw_ptr<Knob>> knobs_;
  raw_ptr<Knob> size_dial_;
};

BEGIN_METADATA(ThemeEditor)
END_METADATA

}  // namespace

std::unique_ptr<views::View> CreateThemeEditor(
    const Theme& theme,
    std::unique_ptr<ExpandOnHoverLock> sidebar_lock,
    base::RepeatingCallback<void(const Theme&, bool)> on_changed) {
  return std::make_unique<ThemeEditor>(theme, std::move(sidebar_lock),
                                       std::move(on_changed));
}

}  // namespace loft
