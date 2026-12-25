// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_THEME_EDITOR_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_THEME_EDITOR_H_

#include <memory>

#include "base/functional/callback.h"

class ExpandOnHoverLock;

namespace views {
class View;
}  // namespace views

namespace loft {

struct Theme;

// Returns the contents of a popover to change `theme` in. `on_changed` gets it
// all the time while the user drags something, and with `is_done` once they let
// go. `sidebar_lock` is held in the meantime.
std::unique_ptr<views::View> CreateThemeEditor(
    const Theme& theme,
    std::unique_ptr<ExpandOnHoverLock> sidebar_lock,
    base::RepeatingCallback<void(const Theme&, bool is_done)> on_changed);

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_THEME_EDITOR_H_
