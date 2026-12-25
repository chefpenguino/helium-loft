// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SCENERY_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SCENERY_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/weak_ptr.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkM44.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/animation/animation_delegate_views.h"
#include "ui/views/view.h"

namespace loft {

struct Theme;

// What is behind new tabs: a landscape and the light that it's in, or a single
// color.
struct Scenery {
  static constexpr int kPlain = -1;

  bool operator==(const Scenery&) const = default;

  // An index in GetScenes(). If it's kPlain, there's only a color, and nothing
  // else in here matters.
  int scene = 0;
  SkColor4f plain_color = SkColors::kBlack;
  // The colors of a theme, see Theme::GetTones(). Without any, the light is
  // that of a clear day, or of a clear night.
  std::vector<SkColor4f> tones;
  // How much is left of all colors, from 0 to 1.
  float saturation = 1.0f;
  bool is_dark = false;
  // How far it is dimmed, from 0 to 1.
  float dimming = 0.0f;
};

// Returns the landscape that goes best with a theme, as an index.
int FindScene(const Theme& theme);

// Returns the landscapes as they are stored, for the function below.
base::span<const uint8_t> GetSceneryData();

// Returns a small picture of a landscape, without the star. Can be called on
// any thread.
SkBitmap PaintScenery(const Scenery& scenery,
                      const gfx::Size& size,
                      base::span<const uint8_t> data);

// Shows a scenery in large pixels, with Helium's logo as its star. When the
// light changes, or the landscape, the new one spreads from there.
class SceneryView : public views::View, public views::AnimationDelegateViews {
  METADATA_HEADER(SceneryView, views::View)

 public:
  SceneryView();
  SceneryView(const SceneryView&) = delete;
  SceneryView& operator=(const SceneryView&) = delete;
  ~SceneryView() override;

  // Without `is_animated`, new colors are there right away. Another landscape
  // always takes its time.
  void Show(const Scenery& scenery, bool is_animated);

  // Shows how far a swipe to `scenery` has come. Show() goes on from there.
  void Track(const Scenery& scenery, float progress);

  // Moves the star up, to leave room for what the page shows below it.
  void SetIsStarHigh(bool is_high);

  // Whether the land may appear a moment after the sky, because something else
  // covers it. Otherwise, that only happens when there's another one to show
  // until then.
  void set_can_be_late(bool can_be_late) { can_be_late_ = can_be_late; }

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override;
  void VisibilityChanged(views::View* starting_from, bool is_visible) override;

  // views::AnimationDelegateViews:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

 private:
  struct Star {
    // Where its middle is, in cells.
    gfx::PointF center;
    // In Oklab.
    SkV4 top_color;
    SkV4 bottom_color;
  };

  void Resize(const gfx::Size& grid);
  // Draws the landscape for the current size. On this thread, that would take
  // longer than a frame.
  void DrawInBackground();
  void SetCells(const gfx::Size& grid, std::vector<uint8_t> cells);
  // Changes what is shown at the end, starting with what can be seen now.
  void ChangeTo(const Scenery& scenery);
  void EndChange();
  Star GetStar() const;
  // Returns the picture, one pixel for each cell. It's still without the star.
  SkBitmap Compose() const;
  void PaintStar(const SkBitmap& picture, int size) const;

  std::optional<Scenery> scenery_;
  bool is_star_high_ = false;
  bool can_be_late_ = false;

  // The landscape, as indices in the palette. Empty until there is one.
  gfx::Size grid_;
  std::vector<uint8_t> cells_;
  std::vector<uint32_t> palette_;
  // Whether it was drawn for this size. If not, it's stretched, or only sky.
  bool is_exact_ = false;
  bool is_drawing_ = false;

  // What it looked like before. Empty if there's no transition.
  SkBitmap old_picture_;
  Star old_star_;
  float progress_ = 1.0f;
  float animation_start_ = 0.0f;
  gfx::LinearAnimation animation_;

  base::WeakPtrFactory<SceneryView> weak_factory_{this};
};

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SCENERY_H_
