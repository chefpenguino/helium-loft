// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_COMMON_LOFT_SIDEBAR_FILTER_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_COMMON_LOFT_SIDEBAR_FILTER_H_

#include <variant>

#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/loft_spaces.h"
#include "chrome/browser/ui/views/tabs/common/tab_collection_node.h"

namespace loft {

// Returns the first tab of a tab, group or split. All others of it are in the
// same space.
inline const tabs::TabInterface* GetFirstTab(const TabCollectionNode* node) {
  while (node && node->type() != TabCollectionNode::Type::TAB) {
    node = node->children().empty() ? nullptr : node->children().front().get();
  }
  return node ? std::get<tabs::ConstDanglingUntriagedTabInterface>(
                    node->GetNodeData())
                    .get()
              : nullptr;
}

// Whether the sidebar leaves out a tab, group or split, because it's in another
// space than the one shown.
inline bool IsHiddenInSidebar(const TabCollectionNode* node) {
  const tabs::TabInterface* const tab = GetFirstTab(node);
  const WindowSpaces* const spaces = tab ? WindowSpaces::Of(tab) : nullptr;
  return spaces && spaces->IsHiddenInSidebar(tab);
}

// Whether a pinned tab or split is a tile, or else a row.
inline bool IsTile(const TabCollectionNode* node) {
  const tabs::TabInterface* const tab = GetFirstTab(node);
  return tab && IsTile(tab);
}

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_COMMON_LOFT_SIDEBAR_FILTER_H_
