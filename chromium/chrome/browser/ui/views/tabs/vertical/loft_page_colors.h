// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_PAGE_COLORS_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_PAGE_COLORS_H_

#include "base/memory/raw_ptr.h"
#include "chrome/browser/ui/views/frame/browser_widget.h"
#include "ui/color/color_provider_key.h"
#include "ui/color/color_provider_source.h"

namespace loft {

// What the web pages of a space know about its colors, like whether they are
// dark. Pages normally follow their window. That would make all of them change
// whenever it shows another space, and back again later.
class PageColors : public ui::ColorProviderSource {
 public:
  explicit PageColors(BrowserWidget* window);
  PageColors(const PageColors&) = delete;
  PageColors& operator=(const PageColors&) = delete;
  ~PageColors() override;

  // Called when the colors of the space may have changed, or the browser's.
  void Update(const BrowserWidget::ColorOverrides& overrides);

  // ui::ColorProviderSource:
  const ui::ColorProvider* GetColorProvider() const override;
  ui::RendererColorMap GetRendererColorMap(
      ui::ColorProviderKey::ColorMode color_mode,
      ui::ColorProviderKey::ForcedColors forced_colors) const override;

 protected:
  // ui::ColorProviderSource:
  ui::ColorProviderKey GetColorProviderKey() const override;

 private:
  const raw_ptr<BrowserWidget> window_;
  ui::ColorProviderKey key_;
};

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_PAGE_COLORS_H_
