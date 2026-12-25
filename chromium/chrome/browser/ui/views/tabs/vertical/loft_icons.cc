// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_icons.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "cc/paint/color_filter.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_icon_data.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/utils/SkParsePath.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/views/controls/label.h"

namespace loft {

namespace {

constexpr float kShapeSize = 24.0f;
// How large the font has to be for an emoji of a given size.
constexpr float kEmojiFontScale = 0.84f;

std::vector<std::string_view> SplitLine(std::string_view line) {
  return base::SplitStringPiece(line, "|", base::KEEP_WHITESPACE,
                                base::SPLIT_WANT_ALL);
}

std::vector<std::string_view> SplitLines(const char* data) {
  return base::SplitStringPiece(data, "\n", base::KEEP_WHITESPACE,
                                base::SPLIT_WANT_NONEMPTY);
}

// Returns the parts of the line of `icon`, or nothing if there's no such icon.
std::vector<std::string_view> FindIcon(std::string_view icon) {
  std::string_view data = kIconData;
  while (!data.empty()) {
    const size_t end = data.find('\n');
    const std::string_view line = data.substr(0, end);
    if (line.starts_with(icon) && line.substr(icon.size()).starts_with('|')) {
      return SplitLine(line);
    }
    data.remove_prefix(end + 1);
  }
  return {};
}

}  // namespace

std::vector<IconEntry> GetIcons() {
  std::vector<IconEntry> icons;
  for (const std::string_view line : SplitLines(kIconData)) {
    const std::vector<std::string_view> parts = SplitLine(line);
    if (!parts[1].empty()) {
      icons.push_back({.icon = parts[0], .name = parts[0], .words = parts[1]});
    }
  }
  return icons;
}

std::vector<IconEntry> GetEmoji() {
  std::vector<IconEntry> emoji;
  for (const std::string_view line : SplitLines(kEmojiData)) {
    const std::vector<std::string_view> parts = SplitLine(line);
    emoji.push_back({.icon = parts[0], .name = parts[1], .words = parts[2]});
  }
  return emoji;
}

void PaintIcon(gfx::Canvas* canvas,
               std::string_view icon,
               const gfx::Rect& bounds,
               int size,
               SkColor color,
               float strength) {
  gfx::ScopedCanvas scoped_canvas(canvas);
  if (base::IsStringASCII(icon)) {
    const gfx::PointF center = gfx::RectF(bounds).CenterPoint();
    canvas->sk_canvas()->translate(center.x() - size / 2.0f,
                                   center.y() - size / 2.0f);
    canvas->sk_canvas()->scale(size / kShapeSize, size / kShapeSize);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    SkColor4f path_color = SkColor4f::FromColor(color);
    const float opacity = path_color.fA * strength;

    const std::vector<std::string_view> parts = FindIcon(icon);
    for (size_t i = 2; i < parts.size(); ++i) {
      std::string_view path = parts[i];
      const bool is_faint = path.starts_with('~');
      if (is_faint) {
        path.remove_prefix(1);
      }
      if (std::optional<SkPath> shape =
              SkParsePath::FromSVGString(std::string(path).c_str())) {
        shape->setFillType(SkPathFillType::kEvenOdd);
        path_color.fA = is_faint ? opacity / 2.0f : opacity;
        flags.setColor(path_color);
        canvas->DrawPath(*shape, flags);
      }
    }
    return;
  }

  if (strength < 1.0f) {
    // Moves each channel towards the brightness of the color.
    const float grey = 1.0f - strength;
    const float r = 0.2126f * grey;
    const float g = 0.7152f * grey;
    const float b = 0.0722f * grey;
    const float matrix[] = {r + strength,
                            g,
                            b,
                            0,
                            0,  //
                            r,
                            g + strength,
                            b,
                            0,
                            0,  //
                            r,
                            g,
                            b + strength,
                            0,
                            0,  //
                            0,
                            0,
                            0,
                            1,
                            0};
    cc::PaintFlags flags;
    flags.setColorFilter(cc::ColorFilter::MakeMatrix(matrix));
    flags.setAlphaf(strength);
    canvas->SaveLayerWithFlags(flags);
  }
  const gfx::FontList& font_list = views::Label::GetDefaultFontList();
  canvas->DrawStringRectWithFlags(
      base::UTF8ToUTF16(icon),
      font_list.DeriveWithSizeDelta(std::lround(size * kEmojiFontScale) -
                                    font_list.GetFontSize()),
      color, bounds, gfx::Canvas::TEXT_ALIGN_CENTER | gfx::Canvas::NO_ELLIPSIS);
}

}  // namespace loft
