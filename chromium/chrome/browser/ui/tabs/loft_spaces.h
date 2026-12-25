// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_TABS_LOFT_SPACES_H_
#define CHROME_BROWSER_UI_TABS_LOFT_SPACES_H_

#include <stdint.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/observer_list.h"
#include "base/observer_list_types.h"
#include "base/scoped_observation.h"
#include "base/supports_user_data.h"
#include "chrome/browser/ui/tabs/loft_theme.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/menus/simple_menu_model.h"

class BrowserWindowInterface;
class PrefRegistrySimple;
class Profile;
class TabStripModel;

namespace content {
class BrowserContext;
class WebContents;
}  // namespace content

// Spaces are named sets of tabs, of which a window shows one at a time.
//
// All tabs stay in the TabStripModel of their window. Each one is marked with
// its space, and the tabs of the spaces that aren't shown are hidden from the
// sidebar and skipped by shortcuts. Tab groups, splits and pins live inside
// spaces.
//
// Essentials are the exception: pins that all spaces share. The sidebar shows
// them as tiles at its top, and other pins as rows above the tabs.
namespace loft {

// Stands in for the space of essentials.
inline constexpr char kEssentials[] = "essentials";
inline constexpr int kMaxEssentials = 12;

// Stands in for the name of a landscape.
inline constexpr char16_t kPlainNewTab[] = u"Plain";

// What new tabs look like.
struct NewTabLook {
  // The landscape, see loft_scenery_data.h. If this is empty, it's the one that
  // goes best with the theme.
  std::u16string scene;
  // How far it's dimmed, from 0 to 1.
  float dimming = 0.0f;
  // Their color without one, as an index in Theme::GetPlainColors().
  int plain_color = Theme::kDefaultPlainColor;
};

struct Space {
  std::string id;
  std::u16string name;
  // See loft_icons.h. Can be empty.
  std::string icon;
  Theme theme;
  NewTabLook new_tab;
};

void RegisterProfilePrefs(PrefRegistrySimple* registry);

// The spaces of a profile, and the space that each of its open tabs is in.
class SpaceList : public base::SupportsUserData::Data {
 public:
  class Observer : public base::CheckedObserver {
   public:
    // The spaces changed, or tabs were moved between them.
    virtual void OnSpacesChanged() = 0;
    // The user is trying out another look for a space.
    virtual void OnLookPreviewed() = 0;
    // `tab` became a pin or an essential, or stopped being the latter.
    virtual void OnPinChanged(tabs::TabInterface* tab) = 0;
  };

  // Returns null if the profile has no spaces, e.g. because it's incognito.
  static SpaceList* Get(content::BrowserContext* context);

  explicit SpaceList(Profile* profile);
  SpaceList(const SpaceList&) = delete;
  SpaceList& operator=(const SpaceList&) = delete;
  ~SpaceList() override;

  void AddObserver(Observer* observer) { observers_.AddObserver(observer); }
  void RemoveObserver(Observer* observer) {
    observers_.RemoveObserver(observer);
  }

  // Never empty.
  const std::vector<Space>& spaces() const { return spaces_; }
  const Space* Find(const std::string& id) const;

  // The space that was shown last in any window, also before a restart.
  const std::string& last_shown() const { return last_shown_; }
  void SetLastShown(const std::string& id);

  // Adds an unnamed space after the others and returns its id.
  std::string Add();
  // Without `save`, only the look of the space can change, but a lot faster.
  void Update(const Space& space, bool save = true);
  // Moves a space by `offset` places.
  void Move(const std::string& id, int offset);
  // Removes a space and hands its tabs to the one next to it.
  void Remove(const std::string& id);

  // Returns the space of `tab`, or null if it hasn't been put in one yet.
  const std::string* SpaceOf(const tabs::TabInterface* tab) const;
  bool IsEssential(const tabs::TabInterface* tab) const;
  void SetSpaceOf(tabs::TabInterface* tab, const std::string& id);
  void Forget(const tabs::TabInterface* tab);
  // Does so for all tabs that were closed while nothing kept track of them.
  void ForgetClosedTabs();

  // Called when `tab` becomes a copy of a pin. Pins remember their space, so
  // that all windows show them in the same one.
  void LinkPin(tabs::TabInterface* tab, const std::string& pin_id);
  // Keeps the space of a pin for its tabs in other windows and after a restart.
  void SavePin(tabs::TabInterface* tab);

  void NotifyChanged();

 private:
  void Save();
  // Writes the session again, because tabs are only saved with their space
  // while there is more than one.
  void SaveTabs();

  const raw_ptr<Profile> profile_;
  std::vector<Space> spaces_;
  std::string last_shown_;
  // Keyed by tab handle, which stays the same when a tab moves between windows.
  std::map<int32_t, std::string> tab_spaces_;
  base::ObserverList<Observer> observers_;
};

// The spaces as seen by one window.
class WindowSpaces : public TabStripModelObserver, public SpaceList::Observer {
 public:
  class Delegate {
   public:
    // `active()` is about to become `id`, respectively has changed.
    virtual void WillSwitchSpace(const std::string& id) = 0;
    virtual void DidSwitchSpace() = 0;
    virtual void SpacesChanged() = 0;
    // Tabs were added or removed, or another one came into view.
    virtual void TabsChanged() = 0;
    // Tabs were added that belong to another space than the one shown.
    virtual void HiddenTabsAdded() = 0;
    virtual void LookPreviewed() = 0;
    // `tab` was pinned or unpinned, or became an essential or stopped being
    // one.
    virtual void PinChanged(tabs::TabInterface* tab) = 0;
    // Returns null if the space that is shown has no colors.
    virtual const Backdrop* GetBackdrop() const = 0;
    // Whether new tabs show a landscape, or a color of the theme.
    virtual bool HasScenery() const = 0;
    // Lets the user change that, from within a new tab.
    virtual void ChooseScenery() = 0;

   protected:
    virtual ~Delegate() = default;
  };

  // Return null if the window has no spaces, e.g. because its tabs are at the
  // top.
  static WindowSpaces* Get(const TabStripModel* model);
  static WindowSpaces* Of(const tabs::TabInterface* tab);

  // `list` and `delegate` must outlive this.
  WindowSpaces(BrowserWindowInterface* browser,
               SpaceList* list,
               Delegate* delegate);
  WindowSpaces(const WindowSpaces&) = delete;
  WindowSpaces& operator=(const WindowSpaces&) = delete;
  ~WindowSpaces() override;

  SpaceList& list() { return *list_; }
  const Backdrop* GetBackdrop() const { return delegate_->GetBackdrop(); }
  bool HasScenery() const { return delegate_->HasScenery(); }
  void ChooseScenery() { delegate_->ChooseScenery(); }

  // The space of the active tab.
  const std::string& active() const { return active_; }

  // Shows the tabs of `id` in the sidebar without activating any of them, as
  // needed halfway through a swipe.
  void Preview(const std::string& id) { shown_ = id; }

  // Goes to a space, to the tab that was last used in it. Opens a new tab if it
  // has none.
  void SwitchTo(const std::string& id);

  // Moves tabs to another space, while the window stays in the current one.
  void MoveTabs(const std::vector<tabs::TabInterface*>& tabs,
                const std::string& id);

  // The tabs of the active space that are neither pinned nor in a group.
  std::vector<tabs::TabInterface*> GetLooseTabs() const;
  void CloseLooseTabs();

  // Moves a group to another space. The window goes along if it shows the
  // group.
  void MoveGroup(const tab_groups::TabGroupId& group, const std::string& id);

  int CountEssentials() const;
  void AddEssentials(const std::vector<tabs::TabInterface*>& tabs);

  // Whether `tab` is outside of the active space, respectively of the one that
  // the sidebar shows.
  bool IsHidden(const tabs::TabInterface* tab) const;
  bool IsHiddenInSidebar(const tabs::TabInterface* tab) const;

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;
  void TabGroupedStateChanged(TabStripModel* model,
                              std::optional<tab_groups::TabGroupId> old_group,
                              std::optional<tab_groups::TabGroupId> new_group,
                              tabs::TabInterface* tab,
                              int index) override;
  void OnSplitTabChanged(const SplitTabChange& change) override;
  void OnTabPinnedStateChanged(tabs::TabInterface* tab, int index) override;

  // SpaceList::Observer:
  void OnSpacesChanged() override;
  void OnLookPreviewed() override;
  void OnPinChanged(tabs::TabInterface* tab) override;

 private:
  // Puts a tab that was just inserted in a space.
  void Adopt(tabs::TabInterface* tab, bool is_first);
  // Returns the index of the tab to show in a space, or kNoTab.
  int FindTabToShow(const std::string& id,
                    const std::vector<tabs::TabInterface*>& except = {}) const;
  void SetActive(const std::string& id);
  void SyncToActiveTab();

  const raw_ptr<TabStripModel> model_;
  const raw_ptr<SpaceList> list_;
  const raw_ptr<Delegate> delegate_;
  std::string active_;
  std::string shown_;
  // The tab that was last active in each space.
  std::map<std::string, tabs::TabHandle> last_tabs_;
  // Another tab is taking the place of one side of a split. If it's from
  // another space, it comes here.
  bool is_changing_split_ = false;
  base::ScopedObservation<SpaceList, SpaceList::Observer> list_observation_{
      this};
};

// The spaces that tabs can be moved to, as a submenu of their context menu.
class MoveToSpaceMenu : public ui::SimpleMenuModel,
                        public ui::SimpleMenuModel::Delegate {
 public:
  // Returns null if there is no other space.
  static std::unique_ptr<MoveToSpaceMenu> Create(
      TabStripModel* model,
      const std::vector<tabs::TabHandle>& tabs);

  MoveToSpaceMenu(TabStripModel* model,
                  const std::vector<tabs::TabHandle>& tabs);
  ~MoveToSpaceMenu() override;

  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override;

 private:
  const raw_ptr<TabStripModel> model_;
  const std::vector<tabs::TabHandle> tabs_;
  // The ids of the spaces, in the order of the items.
  std::vector<std::string> ids_;
};

// The item that makes tabs essentials, in their context menu.
inline constexpr int kAddEssentialsCommandId = 3000;
void AddEssentialsItem(ui::SimpleMenuModel* menu, TabStripModel* model);
bool CanAddEssentials(TabStripModel* model,
                      const std::vector<tabs::TabHandle>& tabs);
void AddEssentials(TabStripModel* model,
                   const std::vector<tabs::TabHandle>& tabs);

// Entry points for Chromium code. They do nothing if WindowSpaces::Get() would
// return null.

// Whether a tab is in a space other than the one its window is in.
bool IsTabHidden(const TabStripModel* model, const tabs::TabInterface* tab);

// Returns what the window is painted with instead of its usual colors, or null.
const Backdrop* GetBackdrop(const TabStripModel* model);

// Whether a new tab page is transparent, as there's something behind it.
bool IsNewTabClear(const content::WebContents* contents);

// Called when the user clicks the button in the new tab page of `tab` that
// customizes it. Returns whether that was handled.
bool CustomizeNewTab(const tabs::TabInterface* tab);

// Whether the sidebar shows a pinned tab as a tile. Without spaces, it does
// that for all of them.
bool IsTile(const tabs::TabInterface* tab);

// Marks a tab that is dragged over the tiles, or away from them.
void SetEssential(tabs::TabInterface* tab, bool is_essential);

// Closing a pin only puts it to sleep. Once it sleeps, closing its row again
// removes it, for which the second function returns true.
bool SleepsWhenClosed(tabs::TabInterface* tab);
bool CloseSleepingPin(TabStripModel* model, const tabs::TabInterface* tab);

// Whether a pinned row shows another page than the one that was pinned.
bool IsAwayFromPin(tabs::TabInterface* tab);

// Opens a new tab if closing `tabs` would leave the active space empty while
// others still have tabs, so that the window stays in it.
void KeepSpaceOpen(TabStripModel* model,
                   const std::vector<tabs::TabHandle>& closing_tabs);

void OnPinLinked(tabs::TabInterface* tab, const std::string& pin_id);

// Saving and restoring the space of a tab with the session.
std::map<std::string, std::string> GetSessionExtraData(
    content::WebContents* contents);
void StashRestoredState(content::WebContents* contents,
                        const std::map<std::string, std::string>& extra_data);

// Closed groups open again with new tabs, in the space that is shown. This puts
// them back in the one that a tab of theirs has in its `extra_data`.
void OnGroupReopened(TabStripModel* model,
                     const std::optional<tab_groups::TabGroupId>& group,
                     const std::map<std::string, std::string>& extra_data);

}  // namespace loft

#endif  // CHROME_BROWSER_UI_TABS_LOFT_SPACES_H_
