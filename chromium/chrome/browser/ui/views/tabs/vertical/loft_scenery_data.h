// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SCENERY_DATA_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SCENERY_DATA_H_

#include <stddef.h>

#include <array>
#include <string_view>

#include "base/containers/span.h"
#include "third_party/skia/include/core/SkColor.h"

namespace loft {

inline constexpr size_t kLandColors = 24;

// The land of a painting, which gets its sky and its light from a theme.
struct Scene {
  std::u16string_view name;
  // The painting that it comes from.
  std::u16string_view title;
  std::u16string_view artist;
  // The colors of themes that it suits best.
  std::array<SkColor, 2> suits;
  // How far down the sky the star is, from 0 to 1.
  float star;
  // How far the land goes along with the color of a light theme.
  float tint;
  // The row of the picture that is the horizon.
  int horizon;
  // Where the picture is in the resource. Its outline comes right after it.
  size_t offset;
  size_t picture_size;
  size_t outline_size;
  // What the picture is made of, from dark to light.
  std::array<SkColor, kLandColors> colors;
};

base::span<const Scene> GetScenes();

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SCENERY_DATA_H_
