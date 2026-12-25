// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/tabs/vertical/loft_new_tab.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/browser/ui/views/frame/contents_web_view.h"
#include "chrome/common/pref_names.h"
#include "chrome/common/webui_url_constants.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/url_constants.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/aura/window.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_solid_color.h"
#include "ui/compositor/layer_surface.h"
#include "ui/views/controls/native/native_view_host.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/view_utils.h"
#include "url/gurl.h"

namespace loft {

namespace {

// The page starts out clear already, see IsNewTabClear(). This is for the parts
// that have a background of their own, and for changing it later on. The names
// of shortcuts can be on top of anything, so they get a bit of a shadow.
constexpr char16_t kClear[] =
    uR"(
{
  const sheet = new CSSStyleSheet();
  sheet.replaceSync(`
    html { --color-new-tab-page-background: transparent !important; }
    body {
      background: transparent !important;
      text-shadow: 0 0 3px #fff, 0 0 6px #fff;
    }
    @media (prefers-color-scheme: dark) {
      body { text-shadow: 0 0 3px #000, 0 0 6px #000; }
    }`);
  document.adoptedStyleSheets = [sheet];
})";
constexpr char16_t kOpaque[] = u"document.adoptedStyleSheets = [];";

// How long it takes at most until a page that was painted can be seen.
constexpr base::TimeDelta kPaintDelay = base::Milliseconds(500);

// Not for the page of an extension that takes the place of new tabs, which has
// another address than it seems.
bool IsNewTab(const GURL& url) {
  return url.SchemeIs(content::kChromeUIScheme) &&
         url.host() == chrome::kChromeUINewTabPageHost;
}

}  // namespace

bool HasWallpaper(const PrefService* prefs) {
  const std::string* const url = prefs->GetDict(prefs::kNtpCustomBackgroundDict)
                                     .FindString("background_url");
  return prefs->GetBoolean(prefs::kNtpCustomBackgroundLocalToDevice) ||
         (url && !url->empty());
}

NewTabPage::NewTabPage(ContentsWebView* pane)
    : content::WebContentsObserver(pane->web_contents()),
      pane_(pane),
      // Below the page.
      view_(pane->AddChildViewAt(std::make_unique<SceneryView>(), 0)),
      attached_subscription_(
          pane->AddWebContentsAttachedCallback(base::BindRepeating(
              [](NewTabPage* page, views::WebView* view) {
                page->Observe(view->web_contents());
                page->Update();
                page->SetFade(0.0f);
              },
              base::Unretained(this)))) {
  view_->SetVisible(false);
  view_->SetBoundsRect(pane->GetLocalBounds());
  pane_observation_.Observe(pane);
}

NewTabPage::~NewTabPage() {
  if (pane_) {
    EndFade();
    scenery_.reset();
    Update();
    pane_->RemoveChildViewT(std::exchange(view_, nullptr));
  }
}

void NewTabPage::Show(const std::optional<Scenery>& scenery, bool is_animated) {
  if (!pane_) {
    return;
  }

  scenery_ = scenery;
  if (scenery) {
    view_->Show(*scenery, is_animated);
  }
  if (ShouldBeShown() != is_shown_) {
    Update();
  }
}

void NewTabPage::SetNext(const std::optional<Scenery>& scenery) {
  scenery_ = scenery;
  if (scenery && pane_) {
    view_->Show(*scenery, /*is_animated=*/true);
  }
}

void NewTabPage::Track(const Scenery& scenery, float progress) {
  if (is_shown_) {
    scenery_ = scenery;
    view_->Track(scenery, progress);
  }
}

void NewTabPage::SetHasShortcuts(bool has_shortcuts) {
  if (pane_) {
    view_->SetIsStarHigh(has_shortcuts);
  }
}

void NewTabPage::BeginFade() {
  EndFade();
  is_fading_ = is_shown_;
  if (pane_) {
    view_->set_can_be_late(true);
  }
}

void NewTabPage::SetFade(float opacity) {
  if (is_fading_ && !is_shown_) {
    SetPageOpacity(opacity);
  }
}

void NewTabPage::EndFade() {
  if (!pane_) {
    return;
  }

  view_->set_can_be_late(false);
  if (is_fading_) {
    is_fading_ = false;
    SetPageOpacity(1.0f);
    UpdateVisibility();
  }
}

void NewTabPage::DidFinishNavigation(content::NavigationHandle* navigation) {
  if (!navigation->IsInPrimaryMainFrame() || !navigation->HasCommitted()) {
    return;
  }

  const bool was_shown = is_shown_;
  Update();
  if (was_shown && !is_shown_) {
    is_leaving_ = true;
    UpdateVisibility();
    ClearBackground();
  }
}

void NewTabPage::RenderViewReady() {
  // This gives the pane its usual color back.
  if (is_leaving_) {
    ClearBackground();
  }
}

void NewTabPage::DidFirstVisuallyNonEmptyPaint() {
  if (is_leaving_) {
    leave_timer_.Start(
        FROM_HERE, kPaintDelay,
        base::BindOnce(&NewTabPage::Update, base::Unretained(this)));
  }
}

void NewTabPage::OnViewBoundsChanged(views::View* view) {
  view_->SetBoundsRect(pane_->GetLocalBounds());
}

void NewTabPage::OnViewHierarchyWillBeDeleted(views::View* view) {
  Observe(nullptr);
  leave_timer_.Stop();
  attached_subscription_ = {};
  pane_observation_.Reset();
  view_ = nullptr;
  pane_ = nullptr;
}

bool NewTabPage::ShouldBeShown() const {
  const content::NavigationEntry* const entry =
      web_contents() ? web_contents()->GetController().GetVisibleEntry()
                     : nullptr;
  return scenery_ && entry && IsNewTab(entry->GetURL());
}

void NewTabPage::Update() {
  leave_timer_.Stop();
  is_leaving_ = false;
  is_shown_ = ShouldBeShown();
  UpdateVisibility();
  content::WebContents* const contents = web_contents();
  if (!contents) {
    return;
  }

  contents->SetPageBaseBackgroundColor(
      is_shown_ ? std::make_optional(SK_ColorTRANSPARENT) : std::nullopt);
  pane_->SetBackgroundVisible(!is_shown_);
  content::RenderFrameHost* const frame = contents->GetPrimaryMainFrame();
  if (IsNewTab(frame->GetLastCommittedURL())) {
    frame->ExecuteJavaScript(is_shown_ ? kClear : kOpaque, base::DoNothing());
  }
}

void NewTabPage::UpdateVisibility() {
  view_->SetVisible(is_shown_ || is_leaving_ || is_fading_);
}

void NewTabPage::ClearBackground() {
  pane_->layer()->AsSolidColor()->SetColor(SkColors::kTransparent);
  if (content::RenderWidgetHostView* const view =
          web_contents()->GetRenderWidgetHostView()) {
    aura::Window* const window = view->GetNativeView();
    window->SetTransparent(true);
    window->layer()->AsSurface()->SetFallbackBackgroundColor(
        SkColors::kTransparent);
  }
}

void NewTabPage::SetPageOpacity(float opacity) {
  for (views::View* child : pane_->children()) {
    if (views::IsViewClass<views::NativeViewHost>(child) && child->layer()) {
      child->layer()->SetOpacity(opacity);
    }
  }
}

}  // namespace loft
