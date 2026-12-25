// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SPACES_VIEW_H_
#define CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SPACES_VIEW_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "chrome/browser/ui/tabs/loft_spaces.h"
#include "chrome/browser/ui/views/frame/browser_widget.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_popover.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_scenery.h"
#include "chrome/browser/ui/views/tabs/vertical/loft_spring.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/compositor/compositor.h"
#include "ui/compositor/compositor_animation_observer.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/controls/menu/menu_types.h"
#include "ui/views/view.h"
#include "ui/views/view_tracker.h"

class BrowserView;
class ExpandOnHoverLock;
class VerticalTabStripRegionView;

namespace views {
class ImageView;
class MenuRunner;
}  // namespace views

namespace loft {

class NewTabPage;
class OldLook;
class OldPage;
class PageColors;
class SpaceTitle;

// The spaces of a sidebar: a row of dots at its bottom, the name of the current
// space at its top, and the way its tabs slide in and out when switching.
class SpacesView : public views::View,
                   public views::ContextMenuController,
                   public ui::CompositorAnimationObserver,
                   public ui::SimpleMenuModel::Delegate,
                   public WindowSpaces::Delegate {
  METADATA_HEADER(SpacesView, views::View)

 public:
  // Adds spaces to `sidebar`, if its window can have them, as soon as the tabs
  // are in there. `content` is the view that holds these. When they move back
  // to the top, RemoveFrom() leaves nothing behind that changes the window.
  static void AddTo(VerticalTabStripRegionView* sidebar,
                    views::View* content,
                    BrowserView* browser_view);
  static void RemoveFrom(views::View* content);

  SpacesView(VerticalTabStripRegionView* sidebar,
             views::View* content,
             BrowserView* browser_view,
             SpaceList* list);
  SpacesView(const SpacesView&) = delete;
  SpacesView& operator=(const SpacesView&) = delete;
  ~SpacesView() override;

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void AddedToWidget() override;
  void RemovedFromWidget() override;
  void OnThemeChanged() override;
  void OnPaint(gfx::Canvas* canvas) override;
  bool OnMousePressed(const ui::MouseEvent& event) override;
  void OnMouseMoved(const ui::MouseEvent& event) override;
  void OnMouseExited(const ui::MouseEvent& event) override;
  std::u16string GetRenderedTooltipText(const gfx::Point& p) const override;
  bool AcceleratorPressed(const ui::Accelerator& accelerator) override;
  bool CanHandleAccelerators() const override;

  // ui::CompositorAnimationObserver:
  void OnAnimationStep(base::TimeTicks time) override;
  void OnCompositingShuttingDown(ui::Compositor* compositor) override;

  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override;

  // ui::SimpleMenuModel::Delegate:
  bool IsCommandIdChecked(int command_id) const override;
  bool IsCommandIdEnabled(int command_id) const override;
  void ExecuteCommand(int command_id, int event_flags) override;
  void OnMenuWillShow(ui::SimpleMenuModel* source) override;
  void MenuClosed(ui::SimpleMenuModel* source) override;

  // WindowSpaces::Delegate:
  void WillSwitchSpace(const std::string& id) override;
  void DidSwitchSpace() override;
  void SpacesChanged() override;
  void TabsChanged() override;
  void HiddenTabsAdded() override;
  void LookPreviewed() override;
  void PinChanged(tabs::TabInterface* tab) override;
  const Backdrop* GetBackdrop() const override;
  bool HasScenery() const override;
  void ChooseScenery() override;

 private:
  class SwipeHandler;

  // The tabs of a space. Pages are next to each other and move through the
  // sidebar.
  struct Page {
    std::string id;
    // Where it is, counted in pages.
    int place = 0;
    // Null for the page that is the real thing, so that it can be used right
    // away.
    raw_ptr<views::ImageView> picture = nullptr;
  };

  // The space that a swipe is on the way to.
  struct Preview {
    std::string id;
    int place;
    // Where the pages were when it came into view.
    float start;
    // What new tabs show in the end, if it's something of ours.
    std::optional<Scenery> scenery;
    // Whether the window gets a different look.
    bool has_look;
  };

  // Undoes everything that isn't undone by destroying this.
  void Retire();

  const std::vector<Space>& all() const;
  int IndexOf(const std::string& id) const;
  // Goes to the space `offset` places away, if there is one.
  void Step(int offset);
  void AddSpace();
  void ShowMenu(const std::string& id,
                const gfx::Rect& anchor,
                views::MenuAnchorPosition position,
                ui::mojom::MenuSourceType source_type);
  void ShowTitleMenu();
  // Open popovers to change the current space.
  void ChooseIcon();
  void SetIcon(const std::string& id, const std::string& icon);
  void EditTheme();
  void SetTheme(const std::string& id, const Theme& theme, bool is_done);
  void ChooseNewTab(const Popover::Anchor& anchor);
  void SetNewTab(const std::string& id, const NewTabLook& look, bool is_done);
  void ShowPopover(const Popover::Anchor& anchor,
                   std::unique_ptr<views::View> contents);
  // Returns the place next to the sidebar, where popovers don't cover it.
  Popover::Anchor GetSidebarAnchor();
  void ClosePopover();

  // Swiping. `x` is how far the fingers have moved since the start, and `speed`
  // is per second.
  void BeginSwipe();
  void MoveSwipe(float x);
  void EndSwipe(float speed);
  void UpdatePreview();

  // Moves everything on until it's at rest.
  void Animate();
  void UpdateSlide();
  void UpdateFades();

  // Adds a page for the space `id`, and turns the one that was real until now
  // into a picture. The tabs are still those of the old space after that.
  void AddPage(const std::string& id, int place);
  void RemovePicture(Page& page);
  Page& real_page() { return pages_.back(); }
  // How much of a page can be seen, from 0 to 1.
  float GetShare(const Page& page) const;
  // Returns the space at a place next to the current one, or null.
  const Space* GetNeighbor(int place) const;
  // Goes to the page of `id` right away, whose tabs have to be shown already.
  void GoToPage(const std::string& id);
  // Does so for the current space, and shows its tabs again if they aren't.
  void EndSlide();
  void MovePages();
  std::unique_ptr<views::ImageView> TakePicture();

  // Lays out the sidebar for the space it's now supposed to show, and scrolls
  // it to where that space was left.
  void ShowPage(const std::string& id);
  void RememberScrollPosition();
  // The views that make up a page: everything but the essentials.
  std::vector<views::View*> GetPageViews() const;

  // Gives the window the look of the space that it shows, and starts to fade to
  // it.
  void UpdateLook();
  // Does it right away, behind a copy of the old one that can fade out.
  void SetLook(const std::string& id);
  void ApplyLook(const std::string& id);
  BrowserWidget::ColorOverrides GetColorOverrides(const std::string& id) const;
  // Changes only what's behind everything, which is cheap enough to do it all
  // the time while the user picks a color.
  void SetBackdrop(const std::string& id);
  std::optional<Backdrop> CreateBackdrop(const std::string& id) const;
  // Gives web pages the colors of the space that they are in.
  void UpdatePageColors();
  // Does so when only the tabs have changed.
  void AssignPageColors();
  bool IsDark(const Theme& theme) const;
  // Puts the scenery of a space behind new tabs. See SceneryView.
  void UpdateNewTabs(const std::string& id, bool is_animated);
  std::optional<Scenery> CreateScenery(const std::string& id) const;
  Scenery GetBestScenery(const Theme& theme) const;
  void OnNewTabPrefsChanged();

  bool CanAnimate() const;
  // The color of what this and the title paint, which fades as well.
  SkColor GetInk() const;
  // Shows where to drop a tab that is being dragged, to make it the first
  // essential.
  void UpdateDropHint();
  void SetIsHovered(bool is_hovered);
  bool HasIcons() const;
  // Only the current space is shown otherwise, in a sidebar that's collapsed.
  bool HasRoomForAll() const;
  int GetDotSpacing() const;
  gfx::Rect GetDotBounds(int index) const;
  gfx::Rect GetAddButtonBounds() const;
  float GetInactiveStrength() const;
  // Whether there's text on the button for new spaces, as long as there's no
  // other space that would show what it does.
  bool HasAddLabel() const;
  // Returns the index of the space whose dot is at `point`, or one of the
  // constants below.
  int GetItemAt(const gfx::Point& point) const;
  void SetHoveredItem(int item);

  static constexpr int kNoItem = -1;
  static constexpr int kAddButton = -2;

  const raw_ptr<VerticalTabStripRegionView> sidebar_;
  const raw_ptr<views::View> content_;
  const raw_ptr<BrowserView> browser_view_;
  std::unique_ptr<WindowSpaces> spaces_;
  // Goes away first when the window closes.
  base::WeakPtr<SpaceTitle> title_;
  views::ViewTracker media_player_;
  // One for each side of a split view.
  std::vector<std::unique_ptr<NewTabPage>> new_tabs_;
  PrefChangeRegistrar prefs_;
  std::unique_ptr<SwipeHandler> swipe_handler_;

  // Never empty. The last one is the real one.
  std::vector<Page> pages_;
  // The place that can be seen, or is in between two pages.
  Spring position_{0.0f};
  // The place of the current space.
  int home_ = 0;
  // Where a swipe began, while the fingers are down.
  std::optional<float> swipe_start_;
  std::optional<Preview> preview_;

  std::optional<Backdrop> backdrop_;
  // The one that the colors of the window belong to. Differs from the above
  // while the user picks a color.
  std::optional<Backdrop> applied_backdrop_;
  std::unique_ptr<OldLook> old_look_;
  std::unique_ptr<OldPage> old_page_;
  // How far the above have faded out, from 0 to 1.
  Spring fade_{1.0f};
  Spring page_fade_{1.0f};
  std::map<std::string, std::unique_ptr<PageColors>> page_colors_;
  bool will_assign_page_colors_ = false;

  // Only there while something moves.
  base::ScopedObservation<ui::Compositor, ui::CompositorAnimationObserver>
      animation_{this};
  base::TimeTicks last_step_;

  std::map<std::string, float> scroll_positions_;

  int hovered_item_ = kNoItem;
  std::string menu_space_;
  std::unique_ptr<ui::SimpleMenuModel> menu_;
  std::unique_ptr<views::MenuRunner> menu_runner_;
  // Keeps the sidebar as it is while the menu is open.
  std::unique_ptr<ExpandOnHoverLock> menu_lock_;
  std::unique_ptr<Popover> popover_;

  base::CallbackListSubscription tab_drag_subscription_;
  base::WeakPtrFactory<SpacesView> weak_factory_{this};
};

}  // namespace loft

#endif  // CHROME_BROWSER_UI_VIEWS_TABS_VERTICAL_LOFT_SPACES_VIEW_H_
