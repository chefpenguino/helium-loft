// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_MEDIA_PLAYER_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_MEDIA_PLAYER_H_

#include <memory>

#include "base/functional/callback.h"
#include "third_party/skia/include/core/SkColor.h"

class BrowserWindowInterface;

namespace views {
class View;
}  // namespace views

namespace loft {

class WindowSpaces;

// Returns a row of buttons for what's playing in a tab of `browser` that can't
// be seen right now. It isn't there otherwise. While the pointer is on it, it
// grows to show what that is, and how far it has got. `get_ink` returns the
// color of its text.
std::unique_ptr<views::View> CreateMediaPlayer(
    BrowserWindowInterface* browser,
    const WindowSpaces* spaces,
    base::RepeatingCallback<SkColor()> get_ink);

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_MEDIA_PLAYER_H_
