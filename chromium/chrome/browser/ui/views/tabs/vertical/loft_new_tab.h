// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_NEW_TAB_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_NEW_TAB_H_

#include <optional>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "base/timer/timer.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_scenery.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/views/view_observer.h"

class ContentsWebView;
class PrefService;

namespace loft {

// Whether new tabs show a wallpaper that was set in Helium's own settings,
// which takes the place of ours.
bool HasWallpaper(const PrefService* prefs);

// Puts a scenery behind the new tab page while `pane` shows it, and makes the
// page transparent. The pane looks like it did before when this is gone.
class NewTabPage : public content::WebContentsObserver,
                   public views::ViewObserver {
 public:
  explicit NewTabPage(ContentsWebView* pane);
  NewTabPage(const NewTabPage&) = delete;
  NewTabPage& operator=(const NewTabPage&) = delete;
  ~NewTabPage() override;

  // Whether new tabs have a scenery.
  bool has_scenery() const { return scenery_.has_value(); }

  // Sets the scenery. Without one, new tabs look like they do in Helium. See
  // SceneryView for the rest.
  void Show(const std::optional<Scenery>& scenery, bool is_animated);
  void Track(const Scenery& scenery, float progress);
  // Sets the scenery for the page that is about to take the place of this one,
  // which stays as it is.
  void SetNext(const std::optional<Scenery>& scenery);
  void SetHasShortcuts(bool has_shortcuts);

  // Called before the pane shows the page of another space. If that takes the
  // place of a new tab, it fades in over the scenery. Otherwise, the old page
  // fades out over it, and SetFade() does nothing.
  void BeginFade();
  void SetFade(float opacity);
  void EndFade();

  // content::WebContentsObserver:
  void DidFinishNavigation(content::NavigationHandle* navigation) override;
  void RenderViewReady() override;
  void DidFirstVisuallyNonEmptyPaint() override;

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* view) override;
  void OnViewHierarchyWillBeDeleted(views::View* view) override;

 private:
  // Whether the pane is supposed to show a new tab with a scenery.
  bool ShouldBeShown() const;
  // Called when the pane shows another page.
  void Update();
  void UpdateVisibility();
  // Clears what's between the scenery and a page, but not the page itself.
  void ClearBackground();
  void SetPageOpacity(float opacity);

  raw_ptr<ContentsWebView> pane_;
  raw_ptr<SceneryView> view_;
  std::optional<Scenery> scenery_;
  // Whether the pane shows a new tab with a scenery.
  bool is_shown_ = false;
  // The user went on from a new tab, which can still be seen until the next
  // page has something to show. So what's behind it has to stay, too.
  bool is_leaving_ = false;
  bool is_fading_ = false;
  base::OneShotTimer leave_timer_;
  base::CallbackListSubscription attached_subscription_;
  base::ScopedObservation<views::View, views::ViewObserver> pane_observation_{
      this};
};

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_NEW_TAB_H_
