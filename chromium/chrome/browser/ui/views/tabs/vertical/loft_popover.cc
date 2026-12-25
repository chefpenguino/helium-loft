// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_popover.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "base/functional/callback_helpers.h"
#include "base/numerics/safe_conversions.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_icons.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/gfx/text_utils.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/label.h"
#include "ui/views/widget/widget.h"

namespace loft {

namespace {

constexpr int kPopoverPadding = 12;
constexpr int kPopoverCornerRadius = 14;
constexpr int kSegmentHeight = 28;
constexpr int kSegmentPadding = 11;
constexpr int kSegmentIconSize = 16;
constexpr float kSegmentCornerRadius = 8.0f;
constexpr int kSliderNameWidth = 84;
constexpr float kSliderMargin = 5.0f;

class PopoverDelegate : public views::BubbleDialogDelegate {
 public:
  explicit PopoverDelegate(const Popover::Anchor& anchor)
      : views::BubbleDialogDelegate(anchor.view.get(),
                                    anchor.arrow,
                                    views::BubbleBorder::DIALOG_SHADOW,
                                    /*autosize=*/true),
        get_anchor_bounds_(anchor.get_bounds) {}
  ~PopoverDelegate() override = default;

  // views::BubbleDialogDelegate:
  gfx::Rect GetAnchorRect() const override { return get_anchor_bounds_.Run(); }

 private:
  const base::RepeatingCallback<gfx::Rect()> get_anchor_bounds_;
};

}  // namespace

Popover::Popover(const Anchor& anchor,
                 std::unique_ptr<views::View> contents,
                 base::OnceClosure on_closed)
    : delegate_(std::make_unique<PopoverDelegate>(anchor)) {
  delegate_->SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
  delegate_->set_margins(gfx::Insets(kPopoverPadding));
  delegate_->set_corner_radius(kPopoverCornerRadius);
  delegate_->SetInitiallyFocusedView(contents->children().front());
  delegate_->SetContentsView(std::move(contents));
  widget_ = views::BubbleDialogDelegate::CreateBubble(
      delegate_.get(),
      base::IgnoreArgs<views::Widget::ClosedReason>(std::move(on_closed)));
  widget_->Show();
}

Popover::~Popover() = default;

Segments::Segments(std::vector<Option> options,
                   int selected,
                   base::RepeatingCallback<void(int)> on_selected)
    : options_(std::move(options)),
      selected_(selected),
      on_selected_(std::move(on_selected)) {
  GetViewAccessibility().SetRole(ax::mojom::Role::kGroup);
}

Segments::~Segments() = default;

void Segments::SetSelected(int index) {
  selected_ = index;
  SchedulePaint();
}

gfx::Size Segments::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  int width = 0;
  for (const Option& option : options_) {
    width = std::max(
        width, option.icon.empty()
                   ? gfx::GetStringWidth(option.name,
                                         views::Label::GetDefaultFontList())
                   : kSegmentIconSize);
  }
  return gfx::Size((width + 2 * kSegmentPadding) * options_.size(),
                   kSegmentHeight);
}

void Segments::OnPaint(gfx::Canvas* canvas) {
  views::View::OnPaint(canvas);
  const SkColor color = GetColorProvider()->GetColor(ui::kColorSysOnSurface);
  for (size_t i = 0; i < options_.size(); ++i) {
    const gfx::Rect bounds = GetOptionBounds(i);
    const bool is_selected = static_cast<int>(i) == selected_;
    if (is_selected) {
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(SkColorSetA(color, 0x1F));
      canvas->DrawRoundRect(gfx::RectF(bounds), kSegmentCornerRadius, flags);
    }

    const SkColor option_color = SkColorSetA(color, is_selected ? 0xFF : 0x99);
    if (options_[i].icon.empty()) {
      canvas->DrawStringRectWithFlags(
          options_[i].name, views::Label::GetDefaultFontList(), option_color,
          bounds, gfx::Canvas::TEXT_ALIGN_CENTER);
    } else {
      PaintIcon(canvas, options_[i].icon, bounds, kSegmentIconSize,
                option_color, /*strength=*/1.0f);
    }
  }
}

bool Segments::OnMousePressed(const ui::MouseEvent& event) {
  for (size_t i = 0; i < options_.size(); ++i) {
    if (event.IsOnlyLeftMouseButton() &&
        GetOptionBounds(i).Contains(event.location()) &&
        static_cast<int>(i) != selected_) {
      SetSelected(i);
      on_selected_.Run(i);
      break;
    }
  }
  return true;
}

std::u16string Segments::GetRenderedTooltipText(const gfx::Point& p) const {
  for (size_t i = 0; i < options_.size(); ++i) {
    if (!options_[i].icon.empty() && GetOptionBounds(i).Contains(p)) {
      return options_[i].name;
    }
  }
  return std::u16string();
}

gfx::Rect Segments::GetOptionBounds(int index) const {
  const int width = GetLocalBounds().width() / options_.size();
  return GetMirroredRect(gfx::Rect(index * width, 0, width, height()));
}

BEGIN_METADATA(Segments)
END_METADATA

Knob::Knob(const std::u16string& name, float* value, ChangeCallback on_changed)
    : name_(name), value_(value), on_changed_(std::move(on_changed)) {
  SetFocusBehavior(FocusBehavior::ALWAYS);
  views::FocusRing::Install(this);
  GetViewAccessibility().SetRole(ax::mojom::Role::kSlider);
  GetViewAccessibility().SetName(name);
  GetViewAccessibility().SetValueForRange(*value);
}

Knob::~Knob() = default;

bool Knob::OnMousePressed(const ui::MouseEvent& event) {
  if (!event.IsOnlyLeftMouseButton()) {
    return false;
  }
  SetValue(GetValueAt(event.location_f(), /*is_dragging=*/false),
           /*is_done=*/false);
  return true;
}

bool Knob::OnMouseDragged(const ui::MouseEvent& event) {
  SetValue(GetValueAt(event.location_f(), /*is_dragging=*/true),
           /*is_done=*/false);
  return true;
}

void Knob::OnMouseReleased(const ui::MouseEvent& event) {
  on_changed_.Run(/*is_done=*/true);
}

void Knob::OnMouseCaptureLost() {
  on_changed_.Run(/*is_done=*/true);
}

bool Knob::OnKeyPressed(const ui::KeyEvent& event) {
  constexpr float kStep = 1.0f / 16.0f;
  switch (event.key_code()) {
    case ui::VKEY_LEFT:
    case ui::VKEY_DOWN:
      SetValue(value() - kStep, /*is_done=*/true);
      return true;
    case ui::VKEY_RIGHT:
    case ui::VKEY_UP:
      SetValue(value() + kStep, /*is_done=*/true);
      return true;
    default:
      return false;
  }
}

void Knob::SetValue(float value, bool is_done) {
  *value_ = std::clamp(value, 0.0f, 1.0f);
  GetViewAccessibility().SetValueForRange(*value_);
  SchedulePaint();
  on_changed_.Run(is_done);
}

BEGIN_METADATA(Knob)
END_METADATA

Slider::Slider(const std::u16string& name,
               float* value,
               ChangeCallback on_changed,
               ColorsCallback get_colors)
    : Knob(name, value, std::move(on_changed)),
      get_colors_(std::move(get_colors)) {}

Slider::~Slider() = default;

gfx::Size Slider::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return gfx::Size(available_size.width().value_or(kSliderNameWidth * 3), 24);
}

void Slider::OnPaint(gfx::Canvas* canvas) {
  views::View::OnPaint(canvas);
  const SkColor ink = GetColorProvider()->GetColor(ui::kColorSysOnSurface);
  canvas->DrawStringRect(
      name(), views::Label::GetDefaultFontList().DeriveWithSizeDelta(-1),
      SkColorSetA(ink, GetEnabled() ? 0xFF : 0x66),
      gfx::Rect(0, 0, kSliderNameWidth, height()));

  gfx::RectF track = GetTrackBounds();
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(SkColorSetA(ink, 0x12));
  if (GetEnabled()) {
    const std::vector<SkColor4f> colors = get_colors_.Run();
    const SkPoint ends[] = {{track.x(), 0.0f}, {track.right(), 0.0f}};
    flags.setColor(SK_ColorBLACK);
    flags.setShader(cc::PaintShader::MakeLinearGradient(
        ends, colors.data(), nullptr, colors.size(), SkTileMode::kClamp));
  }
  canvas->DrawRoundRect(track, track.height() / 2.0f, flags);
  if (GetEnabled()) {
    gfx::RectF handle(std::lerp(track.x() + kSliderMargin,
                                track.right() - kSliderMargin, value()),
                      track.CenterPoint().y(), 0.0f, 0.0f);
    handle.Outset(8.0f);
    PaintHandle(canvas, handle);
  }

  // The track can have the same color as the popover.
  track.Inset(0.5f);
  cc::PaintFlags outline;
  outline.setAntiAlias(true);
  outline.setStyle(cc::PaintFlags::kStroke_Style);
  outline.setStrokeWidth(1.0f);
  outline.setColor(SkColorSetA(ink, 0x26));
  canvas->DrawRoundRect(track, track.height() / 2.0f, outline);
}

gfx::RectF Slider::GetTrackBounds() const {
  // Leaves room for the handle, which is a bit larger.
  return gfx::RectF(kSliderNameWidth, height() / 2.0f - 5.0f,
                    width() - kSliderNameWidth - 4.0f, 10.0f);
}

float Slider::GetValueAt(const gfx::PointF& point, bool is_dragging) {
  gfx::RectF track = GetTrackBounds();
  track.Inset(gfx::InsetsF::VH(0.0f, kSliderMargin));
  return (point.x() - track.x()) / track.width();
}

BEGIN_METADATA(Slider)
END_METADATA

void PaintHandle(gfx::Canvas* canvas, const gfx::RectF& bounds) {
  const float radius = std::min(bounds.width(), bounds.height()) / 2.0f;
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(SK_ColorWHITE);
  flags.setLooper(gfx::CreateShadowDrawLooper({gfx::ShadowValue(
      gfx::Vector2d(0, 1), 5, SkColorSetA(SK_ColorBLACK, 0x66))}));
  canvas->DrawRoundRect(bounds, radius, flags);

  cc::PaintFlags outline;
  outline.setAntiAlias(true);
  outline.setStyle(cc::PaintFlags::kStroke_Style);
  outline.setStrokeWidth(1.0f);
  outline.setColor(SkColorSetA(SK_ColorBLACK, 0x26));
  canvas->DrawRoundRect(bounds, radius, outline);
}

}  // namespace loft
