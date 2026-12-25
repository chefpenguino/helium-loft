// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_page_colors.h"

#include "ui/color/color_provider.h"
#include "ui/color/color_provider_manager.h"
#include "ui/color/color_provider_utils.h"

namespace loft {

PageColors::PageColors(BrowserWidget* window)
    : window_(window), key_(window->GetColorProviderKeyFor({})) {}

PageColors::~PageColors() = default;

void PageColors::Update(const BrowserWidget::ColorOverrides& overrides) {
  const ui::ColorProviderKey key = window_->GetColorProviderKeyFor(overrides);
  if (key != key_) {
    key_ = key;
    NotifyColorProviderChanged();
  }
}

const ui::ColorProvider* PageColors::GetColorProvider() const {
  return ui::ColorProviderManager::Get().GetColorProviderFor(key_);
}

ui::RendererColorMap PageColors::GetRendererColorMap(
    ui::ColorProviderKey::ColorMode color_mode,
    ui::ColorProviderKey::ForcedColors forced_colors) const {
  ui::ColorProviderKey key = key_;
  key.color_mode = color_mode;
  key.forced_colors = forced_colors;
  return ui::CreateRendererColorMap(
      *ui::ColorProviderManager::Get().GetColorProviderFor(key));
}

ui::ColorProviderKey PageColors::GetColorProviderKey() const {
  return key_;
}

}  // namespace loft
