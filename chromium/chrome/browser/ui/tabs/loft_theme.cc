// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/tabs/loft_theme.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <tuple>
#include <utility>

#include "base/no_destructor.h"
#include "cc/paint/draw_looper.h"
#include "cc/paint/paint_canvas.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "third_party/skia/include/core/SkClipOp.h"
#include "third_party/skia/include/core/SkMatrix.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "third_party/skia/include/core/SkRefCnt.h"
#include "third_party/skia/include/core/SkString.h"
#include "third_party/skia/include/core/SkTileMode.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_conversions.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/scoped_canvas.h"

namespace loft {

namespace {

constexpr char kColorsKey[] = "colors";
constexpr char kArrangementKey[] = "arrangement";
constexpr char kSchemeKey[] = "scheme";

struct Number {
  const char* key;
  float Theme::* value;
};
constexpr Number kNumbers[] = {{"brightness", &Theme::brightness},
                               {"strength", &Theme::strength},
                               {"grain", &Theme::grain},
                               {"light", &Theme::light},
                               {"light_size", &Theme::light_size},
                               {"light_angle", &Theme::light_angle},
                               {"drift", &Theme::drift}};

constexpr float kMaxGrain = 0.3f;
constexpr float kMaxDrift = 0.5f;

// Paints everything at once, for each pixel on its own: a gradient, rays of
// light that push it towards its last color, and grain.
constexpr char kShader[] = R"(
uniform float4 shadow;
uniform float4 middle;
uniform float4 highlight;
uniform float2 origin;
uniform float2 size;
uniform float2 direction;
uniform float light;
uniform float zoom;
uniform float arrangement;
uniform float drift;
uniform float grain;
uniform float specks;

float2 hash(float2 p) {
  float3 q = fract(p.xyx * float3(0.1031, 0.1030, 0.0973));
  q += dot(q, q.yzx + 33.33);
  return fract((q.xx + q.yz) * q.zy);
}

float slope(float2 cell, float2 offset, float2 p) {
  return dot(hash(cell + offset) * 2.0 - 1.0, p - offset);
}

// Smooth hills and valleys, one per unit or so.
float noise(float2 p) {
  float2 cell = floor(p);
  p -= cell;
  float2 mixer = p * p * p * (p * (p * 6.0 - 15.0) + 10.0);
  return mix(mix(slope(cell, float2(0.0, 0.0), p),
                 slope(cell, float2(1.0, 0.0), p), mixer.x),
             mix(slope(cell, float2(0.0, 1.0), p),
                 slope(cell, float2(1.0, 1.0), p), mixer.x), mixer.y);
}

float speck(float2 p) {
  float value = hash(p).x;
  return value * value;
}

half4 main(float2 p) {
  p -= origin;
  float2 place = p / size;

  // The rays are hills that are stretched and bent, with nothing in between.
  float2 ray = float2(dot(p, direction),
                      dot(p, direction.yx * float2(-1.0, 1.0)));
  ray = ray * zoom * float2(0.00148, 0.00494) +
        arrangement * float2(17.13, 9.71);
  float bend = noise(ray * float2(0.9, 0.45) + 31.7);
  ray += bend * float2(0.12, 0.24);
  float lit = light * smoothstep(-0.17, 0.415, noise(ray));

  // The gradient goes from corner to corner at most. It gets darker to leave
  // room for the rays.
  float tone = 0.5 - dot(place - 0.5, direction) /
                         (abs(direction.x) + abs(direction.y));
  tone = mix(tone, 1.13 * tone - 0.27, light);
  tone = saturate(mix(tone, 1.0, lit));

  float3 color = tone < 0.5
      ? mix(shadow.xyz, middle.xyz, tone * 2.0)
      : mix(middle.xyz, highlight.xyz, tone * 2.0 - 1.0);
  color.yz += float2(0.6, 0.8) * drift * tone * (1.0 - tone) *
              (bend + 0.5 * (place.y - place.x));

  // From Oklab to sRGB.
  float3 lms = float3(
      dot(color, float3(1.0, 0.3963377774, 0.2158037573)),
      dot(color, float3(1.0, -0.1055613458, -0.0638541728)),
      dot(color, float3(1.0, -0.0894841775, -1.2914855480)));
  lms *= lms * lms;
  color = saturate(float3(
      dot(lms, float3(4.0767416621, -3.3077115913, 0.2309699292)),
      dot(lms, float3(-1.2684380046, 2.6097574011, -0.3413193965)),
      dot(lms, float3(-0.0041960863, -0.7034186147, 1.7076147010))));
  color = max(12.92 * min(color, 0.0031308),
              1.055 * pow(color, float3(1.0 / 2.4)) - 0.055);

  float2 cell = floor(p * specks);
  float2 mixer = p * specks - cell;
  float dust = mix(
      mix(speck(cell), speck(cell + float2(1.0, 0.0)), mixer.x),
      mix(speck(cell + float2(0.0, 1.0)), speck(cell + 1.0), mixer.x), mixer.y);
  color = saturate(color + (dust - 1.0 / 3.0) * grain);
  return half4(half3(color), 1.0);
}
)";

SkColor4f ToColor(const std::tuple<float, float, float>& xyz) {
  const auto [r, g, b] = std::apply(gfx::XYZD50ToSRGB, xyz);
  return {std::clamp(r, 0.0f, 1.0f), std::clamp(g, 0.0f, 1.0f),
          std::clamp(b, 0.0f, 1.0f), 1.0f};
}

// Returns a color that is lighter by `lightness`, on a hue that is `angle`
// radians further, as the eye sees it.
SkColor4f Shift(const SkColor4f& color, float lightness, float angle) {
  const SkV4 lab = ToOklab(color);
  const float sin = std::sin(angle);
  const float cos = std::cos(angle);
  return FromOklab({lab.x + lightness, lab.y * cos - lab.z * sin,
                    lab.y * sin + lab.z * cos, 1.0f});
}

// Returns a color that is closer to black or further away from it if
// `is_dark`, and to white otherwise. See Theme::brightness.
SkColor4f Brighten(const SkColor4f& color, float brightness, bool is_dark) {
  const auto pick = [brightness](float lowest, float middle, float highest) {
    return brightness < 0.5f
               ? std::lerp(lowest, middle, 2.0f * brightness)
               : std::lerp(middle, highest, 2.0f * brightness - 1.0f);
  };
  // Dark windows are a bit darker than the colors that were picked, which would
  // be hard to tell apart otherwise.
  const float scale =
      is_dark ? pick(0.4f, 0.82f, 1.72f) : pick(2.4f, 1.0f, 0.25f);
  // Colors would get too vivid if they kept up with that.
  const float chroma_scale = std::pow(scale, 0.8f);
  const SkV4 lab = ToOklab(color);
  return FromOklab({is_dark ? lab.x * scale : 1.0f - (1.0f - lab.x) * scale,
                    lab.y * chroma_scale, lab.z * chroma_scale, 1.0f});
}

// Returns a color that text can be read on, by making it darker for light text
// or the other way around if it has to be.
SkColor4f MakeReadable(const SkColor4f& color,
                       bool is_dark,
                       bool is_highlight) {
  // These leave a contrast of 3.5 for light text, and of 7 for dark text. Rays
  // of light can be a bit brighter, because they are small.
  const float max_luminance = is_highlight ? 0.32f : 1.05f / 3.5f - 0.05f;
  constexpr float kMinLuminance = 0.05f * 7.0f - 0.05f;

  const auto [x, y, z] = gfx::SRGBToXYZD50(color.fR, color.fG, color.fB);
  if (is_dark && y > max_luminance) {
    const float scale = max_luminance / y;
    return ToColor({x * scale, y * scale, z * scale});
  }
  if (!is_dark && y < kMinLuminance) {
    const float white = (kMinLuminance - y) / (1.0f - y);
    return ToColor({std::lerp(x, 0.9643f, white), std::lerp(y, 1.0f, white),
                    std::lerp(z, 0.8251f, white)});
  }
  return color;
}

}  // namespace

SkV4 ToOklab(const SkColor4f& color) {
  const auto [x, y, z] = gfx::SRGBToXYZD50(color.fR, color.fG, color.fB);
  const auto [l, a, b] = gfx::XYZD50ToOklab(x, y, z);
  return {l, a, b, 1.0f};
}

SkColor4f FromOklab(const SkV4& lab) {
  return ToColor(gfx::OklabToXYZD50(lab.x, lab.y, lab.z));
}

// static
Theme Theme::FromValue(const base::DictValue& value) {
  Theme theme;
  if (const base::ListValue* const colors = value.FindList(kColorsKey)) {
    for (const base::Value& color : *colors) {
      if (color.is_int() && theme.colors.size() < kMaxColors) {
        theme.colors.push_back(SkColorSetA(color.GetInt(), SK_AlphaOPAQUE));
      }
    }
  }
  for (const auto& [key, number] : kNumbers) {
    theme.*number = std::clamp(
        static_cast<float>(value.FindDouble(key).value_or(theme.*number)), 0.0f,
        1.0f);
  }
  theme.arrangement =
      value.FindInt(kArrangementKey).value_or(0) % kArrangements;
  theme.scheme =
      static_cast<Scheme>(std::clamp(value.FindInt(kSchemeKey).value_or(0), 0,
                                     static_cast<int>(Scheme::kMaxValue)));
  return theme;
}

base::DictValue Theme::ToValue() const {
  base::DictValue value;
  base::ListValue list;
  for (const SkColor color : colors) {
    list.Append(static_cast<int>(color & 0xFFFFFF));
  }
  value.Set(kColorsKey, std::move(list));
  for (const auto& [key, number] : kNumbers) {
    value.Set(key, this->*number);
  }
  value.Set(kArrangementKey, arrangement);
  value.Set(kSchemeKey, static_cast<int>(scheme));
  return value;
}

SkColor Theme::Tint(SkColor ink) const {
  if (colors.empty()) {
    return ink;
  }

  const float amount = std::min(strength * 2.0f, 1.0f);
  const SkV4 color = ToOklab(SkColor4f::FromColor(colors[colors.size() / 2]));
  const SkV4 lab = ToOklab(SkColor4f::FromColor(ink));
  // Every color gets as vivid as this, except for grey.
  const float chroma = std::lerp(0.12f, 0.055f, lab.x);
  const float scale =
      amount * chroma / std::max(std::hypot(color.y, color.z), chroma);
  // Neither white nor black has room for a color.
  return FromOklab({std::clamp(lab.x, 0.32f, 0.93f), lab.y + color.y * scale,
                    lab.z + color.z * scale, 1.0f})
      .toSkColor();
}

std::vector<SkColor4f> Theme::GetTones() const {
  std::vector<SkColor4f> tones;
  std::ranges::transform(colors, std::back_inserter(tones),
                         SkColor4f::FromColor);
  if (tones.size() == 1) {
    // A single color isn't flat either.
    tones = {Shift(tones[0], -0.09f, -0.3f), tones[0],
             Shift(tones[0], 0.12f, 0.3f)};
  } else if (tones.size() == 2) {
    tones.insert(tones.begin() + 1,
                 FromOklab((ToOklab(tones[0]) + ToOklab(tones[1])) * 0.5f));
  }
  return tones;
}

float Theme::GetOpacity() const {
  return 0.2f + 0.8f * strength;
}

std::vector<SkColor4f> Theme::GetPlainColors(bool is_dark) const {
  constexpr std::array<float, kPlainShades> kDarkShades = {
      0.125f, 0.15f, 0.185f, 0.225f, 0.275f, 0.33f, 0.39f, 0.455f};
  constexpr std::array<float, kPlainShades> kLightShades = {
      0.985f, 0.977f, 0.967f, 0.955f, 0.935f, 0.905f, 0.865f, 0.815f};
  // The hue of plain grey, in radians. It's a bit cool.
  constexpr float kGreyHue = -1.66f;

  std::array<SkV4, kMaxColors> tones;
  tones.fill(ToOklab(SkColors::kGray));
  std::ranges::transform(GetTones(), tones.begin(), &ToOklab);
  // Goes up to 1 for most colors. The closer they are to black or white, the
  // less it takes.
  const auto get_vividness = [](const SkV4& tone) {
    const float room = std::max(std::min(tone.x, 1.0f - tone.x), 0.05f);
    return std::min(4.0f * std::hypot(tone.y, tone.z) / room, 1.0f);
  };
  const auto get_hue = [&](const SkV4& tone, float grey_hue) {
    return get_vividness(tone) < 0.08f ? grey_hue : std::atan2(tone.z, tone.y);
  };
  const bool is_grey = std::ranges::all_of(
      tones, [&](const SkV4& tone) { return get_vividness(tone) < 0.28f; });

  // The tones of many themes have almost the same hue. So that there's more
  // than one to pick from, the first and the last one move away from the one in
  // the middle, to either side. Greys have to go further to look different.
  const float middle = get_hue(tones[1], kGreyHue);
  const auto get_turn = [&](const SkV4& tone) {
    return std::remainder(get_hue(tone, middle) - middle,
                          2.0f * std::numbers::pi_v<float>);
  };
  const float first = get_turn(tones[0]);
  const float last = get_turn(tones[2]);
  const float side = first > last ? -1.0f : 1.0f;
  const float min_turn = is_grey ? 1.75f : 0.56f;
  const std::array<float, kPlainHues> hues = {
      middle, middle + side * std::min(side * first, -min_turn), middle,
      middle + side * std::max(side * last, min_turn)};

  std::vector<SkColor4f> plain_colors;
  for (int hue = 0; hue < kPlainHues; ++hue) {
    const float vividness = get_vividness(tones[hue == 0 ? 1 : hue - 1]);
    float chroma = is_grey   ? 0.03f
                   : is_dark ? 0.04f + 0.055f * vividness
                             : 0.03f + 0.035f * vividness;
    if (hue == 0) {
      chroma *= is_grey ? 0.0f : 0.35f;
    }
    if (!colors.empty()) {
      chroma *= GetOpacity();
    }
    for (int shade = 0; shade < kPlainShades; ++shade) {
      float lightness = is_dark ? kDarkShades[shade] : kLightShades[shade];
      if (hue == 0 && shade == 0) {
        lightness = is_dark ? 0.0f : 1.0f;
      }
      const float room =
          is_dark ? lightness / 0.4f : (1.0f - lightness) / 0.15f;
      const float shade_chroma = chroma * std::pow(std::min(room, 1.0f), 0.8f);
      plain_colors.push_back(
          FromOklab({lightness, std::cos(hues[hue]) * shade_chroma,
                     std::sin(hues[hue]) * shade_chroma, 1.0f}));
    }
  }
  return plain_colors;
}

Backdrop::Backdrop(const Theme& theme, bool is_dark)
    : theme_(theme), is_dark_(is_dark), darkness_(is_dark ? 1.0f : 0.0f) {
  const std::vector<SkColor4f> tones = theme.GetTones();

  // The colors are glazed over a grey that is almost black or white.
  const float opacity = theme.GetOpacity();
  const float glow = (is_dark_ ? 0.35f : 1.0f) * std::min(opacity, 0.5f);
  const float grey =
      is_dark_ ? 0.16f * (1.0f - glow) : glow + 0.92f * (1.0f - glow);
  const auto get_stop = [&](const SkColor4f& color, bool is_highlight) {
    const SkColor4f glazed = {std::lerp(grey, color.fR, opacity),
                              std::lerp(grey, color.fG, opacity),
                              std::lerp(grey, color.fB, opacity), 1.0f};
    return ToOklab(MakeReadable(Brighten(glazed, theme.brightness, is_dark_),
                                is_dark_, is_highlight));
  };
  stops_ = {get_stop(tones[0], /*is_highlight=*/false),
            get_stop(tones[1], /*is_highlight=*/false),
            get_stop(tones[2], /*is_highlight=*/true)};
}

cc::PaintFlags Backdrop::GetFlags(const gfx::RectF& window,
                                  float scale,
                                  float zoom) const {
  const float angle = theme_.light_angle * 2.0f * std::numbers::pi_v<float>;
  const float light_zoom = std::exp2((0.5f - theme_.light_size) * 3.0f);

  // Compiling the shader once is enough.
  static base::NoDestructor<sk_sp<cc::PaintShader>> compiled;
  sk_sp<cc::PaintShader> shader = cc::PaintShader::MakeSkSLCommand(
      kShader,
      {{SkString("light"), theme_.light},
       {SkString("zoom"), light_zoom / zoom},
       {SkString("arrangement"), static_cast<float>(theme_.arrangement)},
       {SkString("drift"), theme_.drift * kMaxDrift},
       {SkString("grain"), theme_.grain * kMaxGrain},
       // They are as large as a pixel, unless that's too small to see.
       {SkString("specks"), std::min(scale / 1.15f, 1.0f)}},
      {{SkString("origin"), {window.x(), window.y()}},
       {SkString("size"), {window.width(), window.height()}},
       {SkString("direction"), {std::sin(angle), -std::cos(angle)}}},
      {{SkString("shadow"), stops_[0]},
       {SkString("middle"), stops_[1]},
       {SkString("highlight"), stops_[2]}},
      {}, *compiled);
  if (!*compiled) {
    *compiled = shader;
  }

  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setDither(true);
  flags.setShader(std::move(shader));
  return flags;
}

void Backdrop::Paint(gfx::Canvas* canvas,
                     const gfx::SizeF& size,
                     gfx::RectF window) const {
  // In zen mode, the sidebar and the toolbar are painted while they are still
  // outside of the window, and then slide in as they are.
  const auto get_start = [](float start, float window_size, float view_size) {
    return view_size < window_size
               ? std::clamp(start, view_size - window_size, 0.0f)
               : start;
  };
  window.set_origin({get_start(window.x(), window.width(), size.width()),
                     get_start(window.y(), window.height(), size.height())});
  canvas->DrawRect(window, GetFlags(window, canvas->image_scale()));
}

SkColor4f Backdrop::GetMiddleColor() const {
  return FromOklab(stops_[1]);
}

SkColor Backdrop::GetTabColor(bool is_active,
                              bool is_selected,
                              float hover) const {
  const float rest = is_active     ? std::lerp(0.86f, 0.135f, darkness_)
                     : is_selected ? std::lerp(0.55f, 0.12f, darkness_)
                                   : 0.0f;
  const float lit = std::max(rest, std::lerp(0.4f, 0.08f, darkness_));
  return SkColor4f{1.0f, 1.0f, 1.0f, std::lerp(rest, lit, hover)}.toSkColor();
}

SkColor Backdrop::GetTileColor() const {
  return SkColor4f{1.0f, 1.0f, 1.0f, std::lerp(0.42f, 0.06f, darkness_)}
      .toSkColor();
}

SkColor Backdrop::GetCardColor() const {
  const float white = 1.0f - darkness_;
  return SkColor4f{white, white, white, std::lerp(0.55f, 0.24f, darkness_)}
      .toSkColor();
}

float GetDarkness(const Backdrop* backdrop, SkColor ink) {
  if (backdrop) {
    return backdrop->darkness();
  }
  return color_utils::IsDark(ink) ? 0.0f : 1.0f;
}

void PaintCard(gfx::Canvas* canvas,
               const gfx::RectF& bounds,
               float radius,
               const Card& card) {
  // In pixels, to get a sharp line.
  gfx::ScopedCanvas scoped_canvas(canvas);
  const float scale = canvas->UndoDeviceScaleFactor();
  cc::PaintCanvas* const pixels = canvas->sk_canvas();
  const SkRect rect = gfx::RectFToSkRect(gfx::ScaleRect(bounds, scale));
  SkRRect shape = SkRRect::MakeRectXY(rect, radius * scale, radius * scale);

  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  if (card.shadow > 0.0f) {
    const SkColor4f color = {
        0.0f, 0.0f, 0.0f, card.shadow * std::lerp(0.13f, 0.28f, card.darkness)};
    cc::DrawLooperBuilder shadow;
    shadow.AddShadow({0.0f, scale}, 0.9f * scale, color,
                     cc::DrawLooper::kOverrideAlphaFlag);
    cc::PaintFlags shadow_flags = flags;
    shadow_flags.setLooper(shadow.Detach());
    // It would shine through the card.
    gfx::ScopedCanvas scoped_clip(canvas);
    pixels->clipRRect(shape, SkClipOp::kDifference, /*do_anti_alias=*/true);
    pixels->drawRRect(shape, shadow_flags);
  }

  flags.setColor(card.color);
  pixels->drawRRect(shape, flags);

  // The light falls on it from above, and on its edge from the top left. In
  // these coordinates, the card is 1 wide and high.
  flags.setColor(SK_ColorWHITE);
  const auto paint_light = [&](const SkPoint& end, float opacity) {
    const SkPoint line[] = {{0.0f, 0.0f}, end};
    const SkColor4f colors[] = {{1.0f, 1.0f, 1.0f, opacity * card.light},
                                {1.0f, 1.0f, 1.0f, 0.0f}};
    const SkMatrix matrix =
        SkMatrix::RectToRect(SkRect::MakeWH(1.0f, 1.0f), rect);
    flags.setShader(cc::PaintShader::MakeLinearGradient(
        line, colors, /*pos=*/nullptr, 2, SkTileMode::kClamp,
        SkGradient::Interpolation(), /*flags=*/0, &matrix));
    pixels->drawRRect(shape, flags);
  };
  paint_light({0.0f, 1.0f}, std::lerp(0.45f, 0.045f, card.darkness));
  const float line_width = std::max(std::floor(scale), 1.0f);
  flags.setStyle(cc::PaintFlags::kStroke_Style);
  flags.setStrokeWidth(line_width);
  shape.inset(line_width / 2.0f, line_width / 2.0f);
  paint_light({0.8f, 0.8f}, std::lerp(0.75f, 0.27f, card.darkness));
}

}  // namespace loft
