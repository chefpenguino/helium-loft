// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_scenery.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

#include "base/functional/bind.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_view_util.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "cc/paint/paint_canvas.h"
#include "cc/paint/paint_image.h"
#include "chrome/browser/ui/tabs/loft_theme.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_scenery_data.h"
#include "chrome/grit/browser_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "third_party/skia/include/core/SkImageInfo.h"
#include "third_party/skia/include/core/SkPixmap.h"
#include "third_party/skia/include/core/SkSamplingOptions.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/codec/jpeg_codec.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/skia_span_util.h"
#include "ui/views/accessibility/view_accessibility.h"

namespace loft {

namespace {

// Everything is made of cells of about this size, but in whole pixels. In large
// windows, they are larger instead of getting too many.
constexpr float kCellSize = 2.0f;
constexpr int kMaxColumns = 900;

constexpr float kHorizon = 0.545f;
constexpr int kSkyColors = 9;
constexpr int kStarColors = 8;

// How far down the star is on a plain page.
constexpr float kPlainStar = 0.46f;

// The height of the star, as a fraction of the view's. It gets the closest one
// of these sizes, which are those where its shape fits the cells best.
constexpr float kStarSize = 0.092f;
constexpr std::array<int, 3> kStarSizes = {31, 43, 55};

constexpr base::TimeDelta kDuration = base::Milliseconds(750);
// How far the edge of the new light reaches, compared with the way to go.
constexpr float kEdge = 0.35f;

// The light of a clear day, and of a clear night.
constexpr std::array<SkColor, 3> kDay = {0xFF4F93AE, 0xFFA3CADB, 0xFFF3DDD8};
constexpr std::array<SkColor, 3> kNight = {0xFF0E1B36, 0xFF3E5488, 0xFFD6949A};

// The cells in between two colors get one or the other, in a pattern that is as
// even as possible: the lower one of these numbers, the earlier they change.
constexpr auto kThresholds = [] {
  std::array<std::array<uint8_t, 8>, 8> matrix = {};
  for (size_t y = 0; y < 8; ++y) {
    for (size_t x = 0; x < 8; ++x) {
      int value = 0;
      for (int bit = 0; bit < 3; ++bit) {
        const int column = (x >> bit) & 1;
        const int row = (y >> bit) & 1;
        value = value * 4 + (column ^ row) * 2 + row;
      }
      matrix[y][x] = value * 4 + 2;
    }
  }
  return matrix;
}();

SkV4 Mix(const SkV4& from, const SkV4& to, float amount) {
  return from * (1.0f - amount) + to * amount;
}

// Returns the color at `position` on a gradient, from 0 to 1.
SkV4 GetStop(base::span<const SkV4> stops, float position) {
  const float place = position * (stops.size() - 1);
  const size_t index = std::min<size_t>(place, stops.size() - 2);
  return Mix(stops[index], stops[index + 1], place - index);
}

float GetChroma(const SkV4& color) {
  return std::hypot(color.y, color.z);
}

// Returns the same hue with another lightness, and a chroma within the limits.
// Grey stays grey.
SkV4 Tone(const SkV4& color,
          float lightness,
          float min_chroma,
          float max_chroma) {
  const float chroma = GetChroma(color);
  const float scale =
      std::clamp(chroma, min_chroma, max_chroma) / std::max(chroma, 0.01f);
  return {lightness, color.y * scale, color.z * scale, 1.0f};
}

// Returns a color as it can be seen in the end, see Scenery.
SkV4 Finish(const SkV4& color, float saturation, float dimming) {
  const float chroma_scale = saturation * (1.0f - 0.4f * dimming);
  return {color.x * (1.0f - 0.64f * dimming), color.y * chroma_scale,
          color.z * chroma_scale, 1.0f};
}

uint32_t ToPixel(const SkV4& color) {
  return SkPreMultiplyColor(FromOklab(color).toSkColor());
}

base::span<uint32_t> GetPixels(const SkBitmap& bitmap) {
  return base::subtle::reinterpret_span<uint32_t>(
      gfx::SkPixmapToWritableSpan(bitmap.pixmap()));
}

// The colors of a scenery, from the shadows to the light.
std::array<SkV4, 3> GetLight(const Scenery& scenery) {
  std::array<SkV4, 3> light;
  if (scenery.tones.empty()) {
    std::ranges::transform(
        scenery.is_dark ? kNight : kDay, light.begin(),
        [](SkColor color) { return ToOklab(SkColor4f::FromColor(color)); });
  } else {
    std::ranges::transform(scenery.tones, light.begin(), &ToOklab);
  }
  return light;
}

// Returns the colors of the land, and then those of the sky from its top to the
// horizon. A plain page has only one.
std::vector<uint32_t> CreatePalette(const Scenery& scenery) {
  if (scenery.scene == Scenery::kPlain) {
    return {SkPreMultiplyColor(scenery.plain_color.toSkColor())};
  }

  const Scene& scene = GetScenes()[scenery.scene];
  const auto [shadow, middle, highlight] = GetLight(scenery);
  const float middle_chroma = GetChroma(middle);
  std::vector<uint32_t> palette;
  const auto add_color = [&](const SkV4& color) {
    palette.push_back(
        ToPixel(Finish(color, scenery.saturation, scenery.dimming)));
  };

  std::array<SkV4, kLandColors> land;
  std::ranges::transform(scene.colors, land.begin(), [](SkColor color) {
    const SkV4 lab = ToOklab(SkColor4f::FromColor(color));
    // Shadows can be quite blue in paintings.
    return lab.z < 0.0f ? Tone(lab, lab.x, 0.0f, 0.075f) : lab;
  });
  const std::array<SkV4, 5> night = {
      Tone(shadow, 0.15f, 0.015f, 0.045f), Tone(shadow, 0.24f, 0.02f, 0.06f),
      Tone(Mix(shadow, middle, 0.6f), 0.345f, 0.025f, 0.08f),
      Tone(middle, 0.46f, 0.03f, 0.1f),
      Tone(Mix(middle, highlight, 0.7f), 0.66f, 0.035f, 0.1f)};
  const bool is_drab = scene.tint > 0.55f;
  const float darkest = land[1].x;
  const float brightest = land[kLandColors - 2].x;
  for (SkV4 color : land) {
    // Flowers and the like stay more vivid than the rest.
    const float chroma = GetChroma(color);
    const float vividness = std::clamp((chroma - 0.085f) / 0.05f, 0.0f, 1.0f);
    const float brightness =
        std::clamp((color.x - darkest) / (brightest - darkest), 0.0f, 1.0f);
    if (scenery.is_dark) {
      const float level = std::pow(brightness, 1.3f);
      SkV4 lit = GetStop(night, level);
      const float own = (0.34f + 0.42f * vividness) * (is_drab ? 0.5f : 1.0f);
      const float gain = 1.3f * std::min(lit.x / std::max(color.x, 0.2f), 1.0f);
      lit.x += 0.09f * vividness * level;
      lit.y = std::lerp(lit.y, color.y * gain, own);
      lit.z = std::lerp(lit.z, color.z * gain, own);
      add_color(lit);
      continue;
    }

    // Some paintings are a lot darker than others, but the day is as bright in
    // all of them.
    const float lightness =
        std::lerp(color.x, 0.4f + 0.54f * std::pow(brightness, 0.9f), 0.62f);
    const float gain =
        1.08f *
        std::sqrt(std::clamp(lightness / std::max(color.x, 0.25f), 0.7f, 1.5f));
    const float tint =
        scenery.tones.empty()
            ? 0.0f
            : scene.tint * (is_drab ? 1.0f : 1.0f - 0.65f * vividness);
    const float scale = std::max(chroma * 0.9f, 0.035f) *
                        std::min(middle_chroma / 0.05f, 1.0f) /
                        std::max(middle_chroma, 0.01f);
    add_color({lightness, std::lerp(color.y * gain, middle.y * scale, tint),
               std::lerp(color.z * gain, middle.z * scale, tint), 1.0f});
  }

  const std::array<SkV4, 5> sky =
      scenery.is_dark
          ? std::array<SkV4, 5>{Tone(shadow, 0.19f, 0.025f, 0.07f),
                                Tone(Mix(shadow, middle, 0.45f), 0.285f, 0.035f,
                                     0.1f),
                                Tone(middle, 0.4f, 0.04f, 0.12f),
                                Tone(Mix(middle, highlight, 0.45f), 0.53f,
                                     0.045f, 0.12f),
                                Tone(highlight, 0.7f, 0.05f, 0.12f)}
          : std::array<SkV4, 5>{
                Tone(middle, 0.835f, 0.0f, 0.06f),
                Tone(middle, 0.875f, 0.0f, 0.045f),
                Tone(Mix(middle, highlight, 0.5f), 0.905f, 0.0f, 0.035f),
                Tone(highlight, 0.925f, 0.0f, 0.03f),
                Tone(highlight, 0.935f, 0.0f, 0.035f)};
  for (int i = 0; i < kSkyColors; ++i) {
    // At night, the light stays closer to the horizon.
    add_color(GetStop(
        sky, std::pow(i / (kSkyColors - 1.0f), scenery.is_dark ? 1.2f : 1.0f)));
  }
  return palette;
}

// Finds the two colors of a palette that make up another one when they are
// mixed cell by cell.
class Mixer {
 public:
  struct Result {
    static constexpr uint8_t kUnknown = 0xFF;

    uint8_t first = 0;
    uint8_t second = 0;
    // How much there is of the second one, out of 256.
    uint8_t amount = kUnknown;
  };

  explicit Mixer(base::span<const SkColor, kLandColors> colors) {
    std::ranges::transform(colors, colors_.begin(), [](SkColor color) {
      return ToPoint(SkColor4f::FromColor(color));
    });
  }

  const Result& Get(SkColor color) {
    // Colors that are almost the same share a result.
    const int r = SkColorGetR(color) >> 3;
    const int g = SkColorGetG(color) >> 3;
    const int b = SkColorGetB(color) >> 3;
    Result& result = results_[(r << 10) | (g << 5) | b];
    if (result.amount == Result::kUnknown) {
      result = Find(ToPoint(
          {(r + 0.5f) / 32.0f, (g + 0.5f) / 32.0f, (b + 0.5f) / 32.0f, 1.0f}));
    }
    return result;
  }

 private:
  // In here, distances are what the eye makes of them.
  static SkV3 ToPoint(const SkColor4f& color) {
    const SkV4 lab = ToOklab(color);
    return {lab.x, lab.y * 1.8f, lab.z * 1.8f};
  }

  Result Find(const SkV3& point) const {
    const auto nearest =
        std::ranges::min_element(colors_, {}, [&point](const SkV3& color) {
          return (point - color).lengthSquared();
        });
    const uint8_t first = nearest - colors_.begin();
    Result result = {.first = first, .second = first, .amount = 0};
    float best = std::numeric_limits<float>::max();
    for (uint8_t i = 0; i < kLandColors; ++i) {
      // Colors that are too different don't mix.
      const SkV3 way = colors_[i] - *nearest;
      const float distance = way.length();
      if (i == first || distance > 0.2f || distance == 0.0f) {
        continue;
      }
      const float amount = std::clamp(
          (point - *nearest).dot(way) / way.lengthSquared(), 0.0f, 0.5f);
      const float error =
          (*nearest + way * amount - point).length() + 0.1f * distance;
      if (error < best) {
        best = error;
        result.second = i;
        result.amount = amount * 256.0f;
      }
    }
    return result;
  }

  std::array<SkV3, kLandColors> colors_;
  std::vector<Result> results_ = std::vector<Result>(1 << 15);
};

// Returns a copy of `bitmap` whose pixels are of the type SkColor.
SkBitmap ToColors(const SkBitmap& bitmap) {
  SkBitmap colors;
  colors.allocPixels(SkImageInfo::Make(
      bitmap.dimensions(), kBGRA_8888_SkColorType, kUnpremul_SkAlphaType));
  CHECK(bitmap.readPixels(colors.pixmap()));
  return colors;
}

// Returns the picture that a landscape is made from. Only the land is opaque.
SkBitmap LoadLand(const Scene& scene, base::span<const uint8_t> data) {
  const base::span<const uint8_t> files = data.subspan(scene.offset);
  SkBitmap land =
      ToColors(gfx::JPEGCodec::Decode(files.first(scene.picture_size)));
  const SkBitmap outline = ToColors(gfx::PNGCodec::Decode(
      files.subspan(scene.picture_size, scene.outline_size)));
  for (int y = 0; y < land.height(); ++y) {
    for (int x = 0; x < land.width(); ++x) {
      SkColor& color = *land.getAddr32(x, y);
      color = SkColorSetA(color, SkColorGetB(*outline.getAddr32(x, y)));
    }
  }
  land.setImmutable();
  return land;
}

// Returns a sky of `size` cells, as indices in a palette.
std::vector<uint8_t> DrawSky(const gfx::Size& size) {
  const int horizon = base::ClampRound(size.height() * kHorizon);
  std::vector<uint8_t> cells;
  cells.reserve(size.Area64());
  for (int y = 0; y < size.height(); ++y) {
    const float color =
        std::min(static_cast<float>(y) / horizon, 1.0f) * (kSkyColors - 1);
    const int index = std::min(static_cast<int>(color), kSkyColors - 2);
    const int amount = (color - index) * 256.0f;
    for (int x = 0; x < size.width(); ++x) {
      cells.push_back(kLandColors + index +
                      (kThresholds[y % 8][x % 8] < amount ? 1 : 0));
    }
  }
  return cells;
}

// Returns a landscape of `size` cells, as indices in its palette. This takes a
// while, but it can be called on any thread.
std::vector<uint8_t> DrawLandscape(int index,
                                   const gfx::Size& size,
                                   base::span<const uint8_t> data) {
  if (index == Scenery::kPlain) {
    return std::vector<uint8_t>(size.Area64());
  }

  const Scene& scene = GetScenes()[index];
  const SkBitmap land = LoadLand(scene, data);
  // It covers the whole width, and everything from the horizon down.
  const int horizon = base::ClampRound(size.height() * kHorizon);
  const float scale = std::max(static_cast<float>(size.width()) / land.width(),
                               static_cast<float>(size.height() - horizon) /
                                   (land.height() - scene.horizon));
  SkBitmap scaled;
  scaled.allocPixels(
      land.info().makeWH(base::ClampCeil(land.width() * scale),
                         base::ClampCeil(land.height() * scale)));
  land.pixmap().scalePixels(
      scaled.pixmap(),
      scale < 0.5f
          ? SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear)
          : SkSamplingOptions(SkCubicResampler::Mitchell()));
  const int left = (scaled.width() - size.width()) / 2;
  const int top = horizon - base::ClampRound(scene.horizon * scale);

  Mixer mixer(scene.colors);
  std::vector<uint8_t> cells = DrawSky(size);
  for (int y = std::max(top, 0); y < size.height(); ++y) {
    const int row = std::min(y - top, scaled.height() - 1);
    for (int x = 0; x < size.width(); ++x) {
      const SkColor color = *scaled.getAddr32(x + left, row);
      if (SkColorGetA(color) > 0x7F) {
        const Mixer::Result& colors = mixer.Get(color);
        cells[y * size.width() + x] = kThresholds[y % 8][x % 8] < colors.amount
                                          ? colors.second
                                          : colors.first;
      }
    }
  }
  return cells;
}

// Makes a landscape fit another size, without drawing it again.
std::vector<uint8_t> Stretch(const std::vector<uint8_t>& cells,
                             const gfx::Size& size,
                             const gfx::Size& new_size) {
  std::vector<uint8_t> stretched(new_size.Area64());
  const auto get_info = [](const gfx::Size& size) {
    return SkImageInfo::MakeA8(gfx::SizeToSkISize(size));
  };
  SkPixmap(get_info(size), cells.data(), size.width())
      .scalePixels(
          SkPixmap(get_info(new_size), stretched.data(), new_size.width()),
          SkSamplingOptions(SkFilterMode::kNearest));
  return stretched;
}

}  // namespace

int FindScene(const Theme& theme) {
  const std::vector<SkColor4f> tones = theme.GetTones();
  if (tones.empty()) {
    return 0;
  }

  // The colors in the middle say the most about a theme.
  constexpr std::array<float, 3> kWeights = {0.25f, 0.5f, 0.25f};
  const base::span<const Scene> scenes = GetScenes();
  const auto get_distance = [&tones, &kWeights](const Scene& scene) {
    float sum = 0.0f;
    for (size_t i = 0; i < tones.size(); ++i) {
      const SkV4 tone = ToOklab(tones[i]);
      float nearest = std::numeric_limits<float>::max();
      for (const SkColor color : scene.suits) {
        const SkV4 difference = ToOklab(SkColor4f::FromColor(color)) - tone;
        nearest = std::min(nearest,
                           std::hypot(0.4f * difference.x, 1.6f * difference.y,
                                      1.6f * difference.z));
      }
      sum += kWeights[i] * nearest;
    }
    return sum;
  };
  return std::ranges::min_element(scenes, {}, get_distance) - scenes.begin();
}

base::span<const uint8_t> GetSceneryData() {
  return base::as_byte_span(
      ui::ResourceBundle::GetSharedInstance().GetRawDataResource(
          IDR_LOFT_SCENERY));
}

SkBitmap PaintScenery(const Scenery& scenery,
                      const gfx::Size& size,
                      base::span<const uint8_t> data) {
  const std::vector<uint32_t> palette = CreatePalette(scenery);
  SkBitmap bitmap;
  bitmap.allocN32Pixels(size.width(), size.height(), /*isOpaque=*/true);
  std::ranges::transform(DrawLandscape(scenery.scene, size, data),
                         GetPixels(bitmap).begin(),
                         [&palette](uint8_t cell) { return palette[cell]; });
  bitmap.setImmutable();
  return bitmap;
}

SceneryView::SceneryView()
    : views::AnimationDelegateViews(this),
      animation_(kDuration, gfx::LinearAnimation::kDefaultFrameRate, this) {
  SetPaintToLayer();
  SetCanProcessEventsWithinSubtree(false);
  GetViewAccessibility().SetIsIgnored(true);
}

SceneryView::~SceneryView() = default;

void SceneryView::Show(const Scenery& scenery, bool is_animated) {
  if (scenery == scenery_) {
    if (progress_ < 1.0f && !animation_.is_animating()) {
      // The end of a swipe.
      animation_start_ = progress_;
      animation_.SetDuration(kDuration * std::max(1.0f - progress_, 0.4f));
      animation_.Start();
    }
    return;
  }

  if (!is_animated && scenery_ && scenery_->scene == scenery.scene) {
    // Only the colors are different, which may happen again very soon.
    scenery_ = scenery;
    palette_ = CreatePalette(scenery);
    SchedulePaint();
    return;
  }

  ChangeTo(scenery);
  if (!old_picture_.empty()) {
    animation_start_ = 0.0f;
    animation_.SetDuration(kDuration);
    animation_.Start();
  }
}

void SceneryView::Track(const Scenery& scenery, float progress) {
  if (scenery != scenery_) {
    ChangeTo(scenery);
  }
  animation_.Stop();
  if (!old_picture_.empty()) {
    progress_ = progress;
    SchedulePaint();
  }
}

void SceneryView::SetIsStarHigh(bool is_high) {
  if (is_star_high_ != is_high) {
    is_star_high_ = is_high;
    SchedulePaint();
  }
}

void SceneryView::OnPaint(gfx::Canvas* canvas) {
  views::View::OnPaint(canvas);
  if (!scenery_ || size().IsEmpty()) {
    return;
  }

  gfx::ScopedCanvas scoped_canvas(canvas);
  const float scale = canvas->UndoDeviceScaleFactor();
  const int cell_size =
      std::max(base::ClampRound(kCellSize * scale),
               base::ClampCeil(width() * scale / kMaxColumns));
  const gfx::Size grid = gfx::ScaleToCeiledSize(size(), scale / cell_size);
  if (grid != grid_) {
    Resize(grid);
  }
  if (cells_.empty() && old_picture_.empty()) {
    is_exact_ = !can_be_late_ || scenery_->scene == Scenery::kPlain;
    cells_ = is_exact_ ? DrawLandscape(scenery_->scene, grid_, GetSceneryData())
                       : DrawSky(grid_);
  }
  if (!is_exact_ && !is_drawing_) {
    DrawInBackground();
  }

  SkBitmap picture = Compose();
  PaintStar(picture,
            *std::ranges::min_element(kStarSizes, {}, [this](int size) {
              return std::abs(size - grid_.height() * kStarSize);
            }));
  picture.setImmutable();
  canvas->sk_canvas()->drawImageRect(
      cc::PaintImage::CreateFromBitmap(std::move(picture)),
      SkRect::MakeWH(grid_.width(), grid_.height()),
      SkRect::MakeWH(grid_.width() * cell_size, grid_.height() * cell_size),
      SkSamplingOptions(SkFilterMode::kNearest), /*flags=*/nullptr,
      SkCanvas::kFast_SrcRectConstraint);
}

void SceneryView::VisibilityChanged(views::View* starting_from,
                                    bool is_visible) {
  if (!IsDrawn()) {
    EndChange();
  }
}

void SceneryView::AnimationProgressed(const gfx::Animation* animation) {
  progress_ =
      std::lerp(animation_start_, 1.0f,
                gfx::Tween::CalculateValue(gfx::Tween::EASE_OUT_2,
                                           animation->GetCurrentValue()));
  SchedulePaint();
}

void SceneryView::AnimationEnded(const gfx::Animation* animation) {
  EndChange();
}

void SceneryView::Resize(const gfx::Size& grid) {
  if (!cells_.empty()) {
    cells_ = Stretch(cells_, grid_, grid);
    is_exact_ = false;
  }
  // Bars above the page can come and go in the middle of a transition.
  if (!old_picture_.empty()) {
    SkBitmap picture;
    picture.allocPixels(
        old_picture_.info().makeDimensions(gfx::SizeToSkISize(grid)));
    old_picture_.pixmap().scalePixels(
        picture.pixmap(), SkSamplingOptions(SkFilterMode::kNearest));
    old_picture_ = std::move(picture);
    old_star_.center.Scale(static_cast<float>(grid.width()) / grid_.width(),
                           static_cast<float>(grid.height()) / grid_.height());
  }
  grid_ = grid;
}

void SceneryView::DrawInBackground() {
  is_drawing_ = true;
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::TaskPriority::USER_BLOCKING},
      base::BindOnce(&DrawLandscape, scenery_->scene, grid_, GetSceneryData()),
      base::BindOnce(&SceneryView::SetCells, weak_factory_.GetWeakPtr(),
                     grid_));
}

void SceneryView::SetCells(const gfx::Size& grid, std::vector<uint8_t> cells) {
  if (cells_.empty() && animation_.is_animating()) {
    // There was nothing to see yet, so the transition only starts now.
    animation_.SetCurrentValue(0.0);
    progress_ = animation_start_;
  }
  is_drawing_ = false;
  is_exact_ = grid == grid_;
  cells_ = is_exact_ ? std::move(cells) : Stretch(cells, grid, grid_);
  SchedulePaint();
}

void SceneryView::ChangeTo(const Scenery& scenery) {
  SkBitmap picture;
  if (IsDrawn() && !(cells_.empty() && old_picture_.empty()) &&
      gfx::Animation::ShouldRenderRichAnimation()) {
    old_star_ = GetStar();
    picture = cells_.empty() || progress_ == 0.0f ? std::move(old_picture_)
                                                  : Compose();
  }
  animation_.Stop();
  old_picture_ = std::move(picture);
  progress_ = old_picture_.empty() ? 1.0f : 0.0f;

  if (!scenery_ || scenery_->scene != scenery.scene) {
    cells_.clear();
    is_exact_ = false;
    is_drawing_ = false;
    weak_factory_.InvalidateWeakPtrs();
  }
  scenery_ = scenery;
  palette_ = CreatePalette(scenery);
  SchedulePaint();
}

void SceneryView::EndChange() {
  animation_.Stop();
  old_picture_.reset();
  progress_ = 1.0f;
}

SceneryView::Star SceneryView::GetStar() const {
  Star star;
  float height;
  if (scenery_->scene == Scenery::kPlain) {
    height = kPlainStar;
    const SkV4 page = ToOklab(scenery_->plain_color);
    if (page.x < 0.6f) {
      star.top_color = Tone(page, 0.97f, 0.0f, 0.02f);
      star.bottom_color = Tone(page, 0.83f, 0.03f, 0.07f);
    } else {
      star.top_color = Tone(page, page.x - 0.36f, 0.07f, 0.12f);
      star.bottom_color = Tone(page, page.x - 0.23f, 0.06f, 0.1f);
    }
  } else {
    height = kHorizon * GetScenes()[scenery_->scene].star;
    const auto [shadow, middle, highlight] = GetLight(*scenery_);
    // It glows at night, and also by day as soon as the sky gets darker than
    // it.
    const float glow =
        scenery_->is_dark ? 1.0f : std::min(4.0f * scenery_->dimming, 1.0f);
    const float dimming = 0.3f * scenery_->dimming;
    star.top_color = Finish(Mix(Tone(middle, 0.62f, 0.08f, 0.13f),
                                Tone(highlight, 0.97f, 0.0f, 0.03f), glow),
                            scenery_->saturation, dimming);
    star.bottom_color = Finish(
        Mix(Tone(middle, 0.75f, 0.06f, 0.1f),
            Tone(Mix(middle, highlight, 0.6f), 0.83f, 0.02f, 0.09f), glow),
        scenery_->saturation, dimming);
  }
  star.center = {grid_.width() / 2.0f,
                 grid_.height() * height * (is_star_high_ ? 0.6f : 1.0f)};
  if (old_picture_.empty()) {
    return star;
  }

  // It moves on in the meantime.
  const float progress =
      gfx::Tween::CalculateValue(gfx::Tween::EASE_IN_OUT, progress_);
  return {
      .center = gfx::PointF(
          std::lerp(old_star_.center.x(), star.center.x(), progress),
          std::lerp(old_star_.center.y(), star.center.y(), progress)),
      .top_color = Mix(old_star_.top_color, star.top_color, progress),
      .bottom_color = Mix(old_star_.bottom_color, star.bottom_color, progress)};
}

SkBitmap SceneryView::Compose() const {
  SkBitmap picture;
  picture.allocN32Pixels(grid_.width(), grid_.height(), /*isOpaque=*/true);
  base::span<uint32_t> pixels = GetPixels(picture);
  if (old_picture_.empty()) {
    std::ranges::transform(cells_, pixels.begin(),
                           [this](uint8_t cell) { return palette_[cell]; });
    return picture;
  }

  pixels.copy_from(GetPixels(old_picture_));
  if (cells_.empty()) {
    return picture;
  }

  // The new light has reached everything within a circle around the star, whose
  // edge dissolves into cells: each column of the pattern has its own radius.
  const gfx::PointF center = GetStar().center;
  const float farthest =
      gfx::Vector2dF(std::max(center.x(), grid_.width() - center.x()),
                     std::max(center.y(), grid_.height() - center.y()))
          .Length();
  const size_t width = grid_.width();
  base::span<const uint8_t> cells = cells_;
  for (int y = 0; y < grid_.height(); ++y) {
    const base::span<uint32_t> row = pixels.take_first(width);
    const base::span<const uint8_t> new_row = cells.take_first(width);
    const float height = std::abs(y - center.y());
    for (int column = 0; column < 8; ++column) {
      const float radius =
          farthest * (progress_ - kThresholds[y % 8][column] / 256.0f * kEdge) /
          (1.0f - kEdge);
      if (radius <= height) {
        continue;
      }
      const float reach = std::sqrt(radius * radius - height * height);
      const int first = std::max(base::ClampCeil(center.x() - reach), 0);
      const int last =
          std::min(base::ClampFloor(center.x() + reach), grid_.width() - 1);
      for (int x = first + ((column - first) & 7); x <= last; x += 8) {
        row[x] = palette_[new_row[x]];
      }
    }
  }
  return picture;
}

void SceneryView::PaintStar(const SkBitmap& picture, int size) const {
  gfx::Canvas canvas(gfx::Size(size, size), /*image_scale=*/1.0f,
                     /*is_opaque=*/false);
  gfx::PaintVectorIcon(&canvas, vector_icons::kProductIcon, size,
                       SK_ColorBLACK);
  const SkBitmap shape = canvas.GetBitmap();
  const auto is_filled = [&shape](int x, int y) {
    return shape.bounds().contains(x, y) &&
           SkColorGetA(shape.getColor(x, y)) > 0x7F;
  };

  const Star star = GetStar();
  std::array<uint32_t, kStarColors> colors;
  for (int i = 0; i < kStarColors; ++i) {
    colors[i] = ToPixel(
        Mix(star.top_color, star.bottom_color, i / (kStarColors - 1.0f)));
  }
  const gfx::Point origin(base::ClampRound(star.center.x()) - size / 2,
                          base::ClampRound(star.center.y()) - size / 2);
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      const gfx::Point cell(origin.x() + x, origin.y() + y);
      // Round ends would have single cells that stick out.
      const int neighbors = is_filled(x - 1, y) + is_filled(x + 1, y) +
                            is_filled(x, y - 1) + is_filled(x, y + 1);
      if (is_filled(x, y) && neighbors > 1 && gfx::Rect(grid_).Contains(cell)) {
        // The light comes from the top left.
        const float position = (0.7f * y + 0.3f * x) / size;
        *picture.getAddr32(cell.x(), cell.y()) =
            colors[static_cast<size_t>(position * kStarColors)];
      }
    }
  }
}

BEGIN_METADATA(SceneryView)
END_METADATA

}  // namespace loft
