// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_NEW_TAB_PICKER_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_NEW_TAB_PICKER_H_

#include <memory>

#include "base/functional/callback.h"

class ExpandOnHoverLock;
class PrefService;

namespace views {
class View;
}  // namespace views

namespace loft {

struct NewTabLook;
struct Scenery;
struct Space;

// Returns the contents of a popover to choose what new tabs look like in.
// `automatic` is the landscape that goes best with the theme of `space`.
// `on_changed` is called all the time while the user drags something, and with
// `is_done` once they let go. `sidebar_lock` is held in the meantime.
std::unique_ptr<views::View> CreateNewTabPicker(
    const Space& space,
    const Scenery& automatic,
    PrefService* prefs,
    std::unique_ptr<ExpandOnHoverLock> sidebar_lock,
    base::RepeatingCallback<void(const NewTabLook& look, bool is_done)>
        on_changed);

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_NEW_TAB_PICKER_H_
