// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_LOFT_THEME_H_
#define CHROME_BROWSER_UI_TABS_LOFT_THEME_H_

#include <array>
#include <vector>

#include "base/values.h"
#include "cc/paint/paint_flags.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkM44.h"

namespace gfx {
class Canvas;
class RectF;
class SizeF;
}  // namespace gfx

namespace loft {

// The lightness, a and b of a color in Oklab, which mixes colors like the eye
// does.
SkV4 ToOklab(const SkColor4f& color);
SkColor4f FromOklab(const SkV4& lab);

// What a space looks like, as picked by the user.
struct Theme {
  enum class Scheme { kAuto, kLight, kDark, kMaxValue = kDark };

  static constexpr size_t kMaxColors = 3;
  static constexpr int kArrangements = 100;
  // See GetPlainColors().
  static constexpr int kPlainHues = 4;
  static constexpr int kPlainShades = 8;
  static constexpr int kDefaultPlainColor = 3;

  static Theme FromValue(const base::DictValue& value);
  base::DictValue ToValue() const;

  bool operator==(const Theme&) const = default;

  // The colors from the shadows to the light. There are always three, unless
  // the theme has none at all.
  std::vector<SkColor4f> GetTones() const;
  // How much is left of them in the end, from 0 to 1.
  float GetOpacity() const;

  // Returns the colors for plain pages, hue by hue. Each one goes from almost
  // black if `is_dark`, or almost white otherwise, to the shade with the most
  // color. The first has just a hint of it, the others are those of the theme.
  std::vector<SkColor4f> GetPlainColors(bool is_dark) const;

  // Returns `ink`, the color of text, with a touch of the theme's.
  SkColor Tint(SkColor ink) const;

  // From one side of the window to the other. Without any, the window looks
  // like it does in Helium.
  std::vector<SkColor> colors;

  // These go from 0 to 1.
  float brightness = 0.5f;
  // How much there is of the colors, instead of plain grey.
  float strength = 0.45f;
  // Specks like on film.
  float grain = 0.0f;
  // Soft rays of light, in the last one of the colors.
  float light = 0.0f;
  float light_size = 0.4f;
  // Where the light comes from and the colors start, clockwise from the top.
  float light_angle = 0.91f;
  // How far the colors drift apart, some to be warmer and some cooler.
  float drift = 0.0f;

  // One of the many ways in which the light can fall.
  int arrangement = 0;
  Scheme scheme = Scheme::kAuto;
};

// What the colors of a theme put behind everything in a window. The way they
// are mixed with grey follows Ardia, https://github.com/ardia-browser/ardia,
// which is Copyright 2026 Mantra Patel, under the Apache License 2.0.
class Backdrop {
 public:
  // With `is_dark`, text is light. The colors change as far as it takes to read
  // it.
  Backdrop(const Theme& theme, bool is_dark);

  bool operator==(const Backdrop& other) const {
    return theme_ == other.theme_ && is_dark_ == other.is_dark_;
  }

  bool is_dark() const { return is_dark_; }

  // Between 0 and 1 while the window changes from light to dark or back. Only
  // matters for the colors of tabs.
  float darkness() const { return darkness_; }
  void set_darkness(float darkness) { darkness_ = darkness; }

  // Returns what `window` is painted with on a screen with the given `scale`.
  // `zoom` makes the light smaller, for previews.
  cc::PaintFlags GetFlags(const gfx::RectF& window,
                          float scale,
                          float zoom = 1.0f) const;

  // Paints a view that has the given `size`. `window` is relative to it.
  void Paint(gfx::Canvas* canvas,
             const gfx::SizeF& size,
             gfx::RectF window) const;

  // Returns the color in the middle between the shadows and the light.
  SkColor4f GetMiddleColor() const;

  // The colors of a tab, which lets the backdrop shine through. `hover` is how
  // far the pointer has lit it up, from 0 to 1.
  SkColor GetTabColor(bool is_active, bool is_selected, float hover) const;
  SkColor GetTileColor() const;
  // For something with a lot of small text on it.
  SkColor GetCardColor() const;

 private:
  Theme theme_;
  bool is_dark_;
  float darkness_;
  // From the shadows to the light, as lightness, a and b in Oklab.
  std::array<SkV4, 3> stops_;
};

// Something that lies on the sidebar, like a tab. It's a pane of glass that
// catches some light at the top left and casts a small shadow.
struct Card {
  SkColor color;
  // From 0 to 1.
  float light = 0.0f;
  float shadow = 0.0f;
  // Of the sidebar, see Backdrop::darkness().
  float darkness = 1.0f;
};

// Returns the darkness of the sidebar. If there's no backdrop, `ink`, the color
// of its text, tells.
float GetDarkness(const Backdrop* backdrop, SkColor ink);

// The shadow takes up to `kCardShadowHeight` below `bounds`.
inline constexpr int kCardShadowHeight = 2;
void PaintCard(gfx::Canvas* canvas,
               const gfx::RectF& bounds,
               float radius,
               const Card& card);

}  // namespace loft

#endif  // CHROME_BROWSER_UI_TABS_LOFT_THEME_H_
