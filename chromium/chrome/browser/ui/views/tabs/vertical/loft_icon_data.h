// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_ICON_DATA_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_ICON_DATA_H_

namespace loft {

// A line for each icon: its name, words to find it by, and SVG paths in a square
// of 24 units. Those that start with ~ are faint. The ones for buttons have no
// words.
extern const char kIconData[];

// A line for each emoji: the emoji, its name, and words to find it by.
extern const char kEmojiData[];

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_ICON_DATA_H_
