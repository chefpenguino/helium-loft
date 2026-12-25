// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_OLD_LOOK_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_OLD_LOOK_H_

#include <list>
#include <memory>
#include <optional>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "chrome/browser/ui/tabs/loft_theme.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/views/view_tracker.h"

class BrowserView;

namespace ui {
class Layer;
class LayerTreeOwner;
}  // namespace ui

namespace views {
class View;
class Widget;
}  // namespace views

namespace loft {

// Paints everything in `window` again that the backdrop is a part of.
void RepaintBackdrops(views::Widget* window);

// A copy of what a window looks like, in front of it. The window can get other
// colors behind it, and the copy fades out. Things that slide, like tabs, or
// that change on their own, like web pages, aren't part of it.
class OldLook {
 public:
  // `sidebar` holds the tabs. `popover` can be null, and so can `older`, the
  // copy that was still fading out. This one shows the mix of both.
  OldLook(BrowserView* browser_view,
          views::View* sidebar,
          views::Widget* popover,
          const std::optional<Backdrop>& backdrop,
          SkColor ink,
          std::unique_ptr<OldLook> older);
  OldLook(const OldLook&) = delete;
  OldLook& operator=(const OldLook&) = delete;
  ~OldLook();

  void SetOpacity(float opacity);

  // Whether this is exactly what a window with `backdrop` looks like.
  bool Shows(const std::optional<Backdrop>& backdrop) const {
    return !older_ && backdrop == backdrop_;
  }
  const std::optional<Backdrop>& backdrop() const { return backdrop_; }

  // The color of text on it.
  SkColor ink() const { return ink_; }

  // How many copies there are, including this one.
  int CountCopies() const { return older_ ? older_->CountCopies() + 1 : 1; }

 private:
  struct NewControl {
    views::ViewTracker view;
    // What it has without the fade, and with it. In frameless mode, the buttons
    // of the window come and go with the toolbar.
    float own_opacity = 1.0f;
    float opacity = 1.0f;
  };

  // Some controls have a layer of their own in front of the window's, so the
  // copy of that doesn't cover them. It gets copies of them, too, and they fade
  // in.
  void CopyControls(views::View* view);
  void FadeControls(float progress);

  const std::optional<Backdrop> backdrop_;
  const SkColor ink_;
  std::unique_ptr<OldLook> older_;
  // The first one is that of the window.
  std::vector<std::unique_ptr<ui::Layer>> layers_;
  std::vector<std::unique_ptr<ui::LayerTreeOwner>> old_controls_;
  std::list<NewControl> new_controls_;
};

// A copy of the web page that a window shows, in front of the one that takes
// its place.
class OldPage {
 public:
  // `older` is the copy that was still fading out, if any.
  OldPage(BrowserView* browser_view, std::unique_ptr<OldPage> older);
  OldPage(const OldPage&) = delete;
  OldPage& operator=(const OldPage&) = delete;
  ~OldPage();

  void SetOpacity(float opacity);

 private:
  const raw_ptr<BrowserView> browser_view_;
  std::unique_ptr<ui::LayerTreeOwner> layers_;
};

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_OLD_LOOK_H_
