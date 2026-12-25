// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_ICON_PICKER_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_ICON_PICKER_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"

class ExpandOnHoverLock;

namespace views {
class View;
}  // namespace views

namespace loft {

// Returns the contents of a popover to choose an icon in. `on_picked` gets the
// icon, or nothing if the user wants none. `sidebar_lock` is held in the
// meantime.
std::unique_ptr<views::View> CreateIconPicker(
    const std::string& current,
    std::unique_ptr<ExpandOnHoverLock> sidebar_lock,
    base::OnceCallback<void(const std::string&)> on_picked);

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_ICON_PICKER_H_
