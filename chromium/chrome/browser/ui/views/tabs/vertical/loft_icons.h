// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_ICONS_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_ICONS_H_

#include <string_view>
#include <vector>

#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/geometry/rect.h"

namespace gfx {
class Canvas;
}  // namespace gfx

namespace loft {

// The icon of a space is an emoji, or the name of one of the icons that come
// with the browser.
struct IconEntry {
  std::string_view icon;
  std::string_view name;
  std::string_view words;
};

// These list all there are to choose from.
std::vector<IconEntry> GetIcons();
std::vector<IconEntry> GetEmoji();

// Paints `icon` in the middle of `bounds`, `size` units large. Emoji have their
// own colors, which fade to grey with a `strength` below 1.
void PaintIcon(gfx::Canvas* canvas,
               std::string_view icon,
               const gfx::Rect& bounds,
               int size,
               SkColor color,
               float strength);

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_ICONS_H_
