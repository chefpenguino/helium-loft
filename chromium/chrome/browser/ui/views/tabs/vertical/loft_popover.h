// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_POPOVER_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_POPOVER_H_

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/view.h"

namespace gfx {
class Rect;
class RectF;
}  // namespace gfx

namespace views {
class BubbleDialogDelegate;
class Widget;
}  // namespace views

namespace loft {

// Shows `contents` with the keyboard in the first view in them. When the user
// clicks somewhere else, `on_closed` has to delete this.
class Popover {
 public:
  // Where it opens: next to something in `view`, on the side that is opposite
  // of `arrow`.
  struct Anchor {
    raw_ptr<views::View> view;
    // On the screen.
    base::RepeatingCallback<gfx::Rect()> get_bounds;
    views::BubbleBorder::Arrow arrow;
  };

  Popover(const Anchor& anchor,
          std::unique_ptr<views::View> contents,
          base::OnceClosure on_closed);
  Popover(const Popover&) = delete;
  Popover& operator=(const Popover&) = delete;
  ~Popover();

  views::Widget* widget() { return widget_.get(); }

 private:
  const std::unique_ptr<views::BubbleDialogDelegate> delegate_;
  std::unique_ptr<views::Widget> widget_;
};

// A switch between a few options in a row.
class Segments : public views::View {
  METADATA_HEADER(Segments, views::View)

 public:
  struct Option {
    std::u16string name;
    // Shown instead of the name, if there is one. See loft_icons.h.
    std::string_view icon;
  };

  Segments(std::vector<Option> options,
           int selected,
           base::RepeatingCallback<void(int)> on_selected);
  Segments(const Segments&) = delete;
  Segments& operator=(const Segments&) = delete;
  ~Segments() override;

  void SetSelected(int index);

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void OnPaint(gfx::Canvas* canvas) override;
  bool OnMousePressed(const ui::MouseEvent& event) override;
  std::u16string GetRenderedTooltipText(const gfx::Point& p) const override;

 private:
  gfx::Rect GetOptionBounds(int index) const;

  const std::vector<Option> options_;
  int selected_;
  const base::RepeatingCallback<void(int)> on_selected_;
};

// Something to set a number from 0 to 1 with.
class Knob : public views::View {
  METADATA_HEADER(Knob, views::View)

 public:
  // `is_done` is false while the user is still dragging.
  using ChangeCallback = base::RepeatingCallback<void(bool is_done)>;

  // `value` must outlive this.
  Knob(const std::u16string& name, float* value, ChangeCallback on_changed);
  Knob(const Knob&) = delete;
  Knob& operator=(const Knob&) = delete;
  ~Knob() override;

  // views::View:
  bool OnMousePressed(const ui::MouseEvent& event) override;
  bool OnMouseDragged(const ui::MouseEvent& event) override;
  void OnMouseReleased(const ui::MouseEvent& event) override;
  void OnMouseCaptureLost() override;
  bool OnKeyPressed(const ui::KeyEvent& event) override;

 protected:
  const std::u16string& name() const { return name_; }
  float value() const { return *value_; }

  virtual float GetValueAt(const gfx::PointF& point, bool is_dragging) = 0;

 private:
  void SetValue(float value, bool is_done);

  const std::u16string name_;
  const raw_ptr<float> value_;
  const ChangeCallback on_changed_;
};

// A slider with its name in front of it.
class Slider : public Knob {
  METADATA_HEADER(Slider, Knob)

 public:
  // Returns the colors of the track, from one end to the other.
  using ColorsCallback = base::RepeatingCallback<std::vector<SkColor4f>()>;

  Slider(const std::u16string& name,
         float* value,
         ChangeCallback on_changed,
         ColorsCallback get_colors);
  Slider(const Slider&) = delete;
  Slider& operator=(const Slider&) = delete;
  ~Slider() override;

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void OnPaint(gfx::Canvas* canvas) override;

 private:
  gfx::RectF GetTrackBounds() const;

  // Knob:
  float GetValueAt(const gfx::PointF& point, bool is_dragging) override;

  const ColorsCallback get_colors_;
};

// Paints something that can be grabbed: white, with an outline and a shadow
// that make it stand out from light backgrounds.
void PaintHandle(gfx::Canvas* canvas, const gfx::RectF& bounds);

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_POPOVER_H_
