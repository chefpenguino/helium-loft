// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_icon_picker.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_icons.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_popover.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/controls/scrollbar/overlay_scroll_bar.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"

namespace loft {

namespace {

constexpr int kColumns = 8;
constexpr int kCellSize = 34;
constexpr int kCellIconSize = 20;
constexpr int kGridHeight = 8 * kCellSize;
constexpr int kNothing = -1;

using PickCallback = base::OnceCallback<void(const std::string&)>;

// All icons in rows. Only paints those that can be seen.
class IconGrid : public views::View {
  METADATA_HEADER(IconGrid, views::View)

 public:
  explicit IconGrid(base::RepeatingCallback<void(std::string_view)> on_picked)
      : on_picked_(std::move(on_picked)) {
    GetViewAccessibility().SetRole(ax::mojom::Role::kGrid);
    GetViewAccessibility().SetName(u"Icons");
  }
  ~IconGrid() override = default;

  void Show(std::vector<IconEntry> entries, int highlighted) {
    entries_ = std::move(entries);
    highlighted_ = highlighted;
    PreferredSizeChanged();
    SchedulePaint();
    ScrollRectToVisible(GetCellBounds(std::max(0, highlighted_)));
  }

  // Moves the highlight by `offset` places.
  void Move(int offset) {
    const int count = entries_.size();
    const int target =
        highlighted_ == kNothing ? 0 : std::max(0, highlighted_) + offset;
    if (target >= 0 && target < count) {
      Highlight(target);
      ScrollRectToVisible(GetCellBounds(target));
    }
  }

  void PickHighlighted() {
    if (highlighted_ != kNothing) {
      on_picked_.Run(entries_[highlighted_].icon);
    }
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    const int rows = (entries_.size() + kColumns - 1) / kColumns;
    return gfx::Size(kColumns * kCellSize, rows * kCellSize);
  }

  void OnPaint(gfx::Canvas* canvas) override {
    views::View::OnPaint(canvas);
    gfx::Rect clip;
    if (!canvas->GetClipBounds(&clip)) {
      return;
    }

    const SkColor color = GetColorProvider()->GetColor(ui::kColorSysOnSurface);
    const int first = std::max(0, clip.y() / kCellSize) * kColumns;
    const int last =
        std::min(static_cast<int>(entries_.size()),
                 (clip.bottom() + kCellSize - 1) / kCellSize * kColumns);
    for (int i = first; i < last; ++i) {
      const gfx::Rect bounds = GetCellBounds(i);
      if (i == highlighted_) {
        cc::PaintFlags flags;
        flags.setAntiAlias(true);
        flags.setColor(SkColorSetA(color, 0x24));
        gfx::RectF highlight(bounds);
        highlight.Inset(1.0f);
        canvas->DrawRoundRect(highlight, 8.0f, flags);
      }
      PaintIcon(canvas, entries_[i].icon, bounds, kCellIconSize, color,
                /*strength=*/1.0f);
    }
  }

  void OnMouseMoved(const ui::MouseEvent& event) override {
    Highlight(GetIndexAt(event.location()));
  }
  void OnMouseExited(const ui::MouseEvent& event) override {
    Highlight(kNothing);
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    const int index = GetIndexAt(event.location());
    if (event.IsOnlyLeftMouseButton() && index != kNothing) {
      on_picked_.Run(entries_[index].icon);
    }
    return true;
  }

  std::u16string GetRenderedTooltipText(const gfx::Point& p) const override {
    const int index = GetIndexAt(p);
    if (index == kNothing) {
      return std::u16string();
    }
    std::string name(entries_[index].name);
    std::ranges::replace(name, '-', ' ');
    return base::UTF8ToUTF16(name);
  }

 private:
  gfx::Rect GetCellBounds(int index) const {
    return gfx::Rect(index % kColumns * kCellSize, index / kColumns * kCellSize,
                     kCellSize, kCellSize);
  }

  int GetIndexAt(const gfx::Point& point) const {
    const int column = point.x() / kCellSize;
    const int index = point.y() / kCellSize * kColumns + column;
    return GetLocalBounds().Contains(point) && column < kColumns &&
                   index < static_cast<int>(entries_.size())
               ? index
               : kNothing;
  }

  void Highlight(int index) {
    if (index != highlighted_) {
      SchedulePaintInRect(GetCellBounds(std::max(0, highlighted_)));
      highlighted_ = index;
      SchedulePaintInRect(GetCellBounds(std::max(0, highlighted_)));
    }
  }

  const base::RepeatingCallback<void(std::string_view)> on_picked_;
  std::vector<IconEntry> entries_;
  int highlighted_ = kNothing;
};

BEGIN_METADATA(IconGrid)
END_METADATA

class IconPicker : public views::BoxLayoutView,
                   public views::TextfieldController {
  METADATA_HEADER(IconPicker, views::BoxLayoutView)

 public:
  IconPicker(const std::string& current,
             std::unique_ptr<ExpandOnHoverLock> sidebar_lock,
             PickCallback on_picked)
      : current_(current),
        // Start with the kind that is in use.
        shows_emoji_(!current.empty() && !base::IsStringASCII(current)),
        sidebar_lock_(std::move(sidebar_lock)),
        on_picked_(std::move(on_picked)) {
    SetOrientation(views::BoxLayout::Orientation::kVertical);
    SetBetweenChildSpacing(8);

    search_ = AddChildView(std::make_unique<views::Textfield>());
    search_->SetController(this);
    search_->SetPlaceholderText(u"Search icons and emoji");
    search_->GetViewAccessibility().SetName(u"Search icons and emoji");

    auto* const scroll_view = AddChildView(std::make_unique<views::ScrollView>(
        views::ScrollView::ScrollWithLayers::kDisabled));
    scroll_view->SetHorizontalScrollBarMode(
        views::ScrollView::ScrollBarMode::kDisabled);
    scroll_view->SetBackgroundColor(std::nullopt);
    scroll_view->SetDrawOverflowIndicator(false);
    scroll_view->ClipHeightTo(kGridHeight, kGridHeight);
    // Only there while it's needed, and above the icons.
    scroll_view->SetVerticalScrollBar(std::make_unique<views::OverlayScrollBar>(
        views::ScrollBar::Orientation::kVertical));
    grid_ = scroll_view->SetContents(std::make_unique<IconGrid>(
        base::BindRepeating(&IconPicker::Pick, base::Unretained(this))));

    auto* const footer = AddChildView(std::make_unique<views::BoxLayoutView>());
    auto* const kinds = footer->AddChildView(std::make_unique<Segments>(
        std::vector<Segments::Option>{{u"Icons"}, {u"Emoji"}},
        shows_emoji_ ? 1 : 0,
        base::BindRepeating(&IconPicker::ShowKind, base::Unretained(this))));
    footer->SetFlexForView(kinds, 0);
    if (!current.empty()) {
      footer->SetFlexForView(
          footer->AddChildView(std::make_unique<views::View>()), 1);
      footer->AddChildView(std::make_unique<views::MdTextButton>(
          base::BindRepeating(&IconPicker::Pick, base::Unretained(this),
                              std::string_view()),
          u"Remove"));
    }

    Update();
  }
  ~IconPicker() override = default;

  // views::TextfieldController:
  void ContentsChanged(views::Textfield* sender,
                       const std::u16string& new_contents) override {
    Update();
  }

  bool HandleKeyEvent(views::Textfield* sender,
                      const ui::KeyEvent& event) override {
    if (event.type() != ui::EventType::kKeyPressed) {
      return false;
    }
    switch (event.key_code()) {
      case ui::VKEY_RETURN:
        grid_->PickHighlighted();
        return true;
      case ui::VKEY_DOWN:
        grid_->Move(kColumns);
        return true;
      case ui::VKEY_UP:
        grid_->Move(-kColumns);
        return true;
      // The cursor doesn't need these at the end of the text.
      case ui::VKEY_RIGHT:
        if (search_->GetCursorPosition() == search_->GetText().size()) {
          grid_->Move(1);
          return true;
        }
        return false;
      case ui::VKEY_LEFT:
        if (search_->GetText().empty()) {
          grid_->Move(-1);
          return true;
        }
        return false;
      default:
        return false;
    }
  }

 private:
  void ShowKind(int kind) {
    shows_emoji_ = kind == 1;
    search_->SetText(std::u16string());
    Update();
  }

  void Update() {
    const std::string query = base::ToLowerASCII(
        base::UTF16ToUTF8(base::CollapseWhitespace(search_->GetText(), true)));
    if (query.empty()) {
      std::vector<IconEntry> entries = shows_emoji_ ? GetEmoji() : GetIcons();
      const auto it = std::ranges::find(entries, current_, &IconEntry::icon);
      const int index = it == entries.end() ? kNothing : it - entries.begin();
      grid_->Show(std::move(entries), index);
      return;
    }

    // The better matches come first: names that start with the word, then
    // others that have it, then what is merely about it.
    std::array<std::vector<IconEntry>, 3> matches;
    for (const std::vector<IconEntry>& entries : {GetIcons(), GetEmoji()}) {
      for (const IconEntry& entry : entries) {
        const size_t position = entry.name.find(query);
        if (position != std::string_view::npos) {
          matches[position == 0 ? 0 : 1].push_back(entry);
        } else if (entry.words.starts_with(query) ||
                   entry.words.find(" " + query) != std::string_view::npos) {
          matches[2].push_back(entry);
        }
      }
    }
    std::vector<IconEntry> found;
    for (std::vector<IconEntry>& group : matches) {
      std::ranges::move(group, std::back_inserter(found));
    }
    const int highlighted = found.empty() ? kNothing : 0;
    grid_->Show(std::move(found), highlighted);
  }

  void Pick(std::string_view icon) {
    if (on_picked_) {
      std::move(on_picked_).Run(std::string(icon));
    }
  }

  const std::string current_;
  bool shows_emoji_;
  const std::unique_ptr<ExpandOnHoverLock> sidebar_lock_;
  PickCallback on_picked_;
  raw_ptr<views::Textfield> search_;
  raw_ptr<IconGrid> grid_;
};

BEGIN_METADATA(IconPicker)
END_METADATA

}  // namespace

std::unique_ptr<views::View> CreateIconPicker(
    const std::string& current,
    std::unique_ptr<ExpandOnHoverLock> sidebar_lock,
    PickCallback on_picked) {
  return std::make_unique<IconPicker>(current, std::move(sidebar_lock),
                                      std::move(on_picked));
}

}  // namespace loft
