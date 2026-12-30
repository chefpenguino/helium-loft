// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/tabs/loft_spaces.h"

#include <algorithm>
#include <array>
#include <utility>

#include "base/containers/map_util.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/uuid.h"
#include "base/values.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/tabs/helium_pins_list.h"
#include "chrome/browser/ui/tabs/helium_pins_tab_controller.h"
#include "chrome/browser/ui/tabs/helium_pins_util.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_delegate.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/tabs/public/tab_group.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_user_data.h"
#include "ui/gfx/range/range.h"
#include "url/gurl.h"

namespace loft {

namespace {

constexpr char kSpacesPref[] = "helium_loft.spaces";
constexpr char kPinsPref[] = "helium_loft.pins";
constexpr char kLastShownPref[] = "helium_loft.last_shown";
constexpr char kIdKey[] = "id";
constexpr char kNameKey[] = "name";
constexpr char kIconKey[] = "icon";
constexpr char kThemeKey[] = "theme";
constexpr char kNewTabKey[] = "new_tab";
constexpr char kNewTabDimmingKey[] = "new_tab_dimming";
constexpr char kNewTabColorKey[] = "new_tab_color";
constexpr char kSessionKey[] = "helium_loft.space";

// The ids of commands have to be unique in the whole context menu of tabs. See
// ExistingBaseSubMenuModel for others.
constexpr int kMinMoveToSpaceCommandId = 3001;

// The colors that new spaces get in turn.
constexpr std::array<SkColor, 8> kNewSpaceColors = {
    SkColorSetRGB(0x46, 0x91, 0xC3), SkColorSetRGB(0xD3, 0x7B, 0x8B),
    SkColorSetRGB(0x3E, 0xB4, 0x89), SkColorSetRGB(0xD8, 0x72, 0x49),
    SkColorSetRGB(0x78, 0x73, 0xAF), SkColorSetRGB(0xE3, 0xAC, 0x38),
    SkColorSetRGB(0xC0, 0x7A, 0x98), SkColorSetRGB(0xC1, 0x57, 0x5C)};

std::map<const TabStripModel*, WindowSpaces*>& GetWindows() {
  static base::NoDestructor<std::map<const TabStripModel*, WindowSpaces*>>
      windows;
  return *windows;
}

int GetKey(const tabs::TabInterface* tab) {
  return tab->GetHandle().raw_value();
}

// Returns the tabs that are still open.
std::vector<tabs::TabInterface*> GetTabs(
    const std::vector<tabs::TabHandle>& handles) {
  std::vector<tabs::TabInterface*> tabs;
  for (const tabs::TabHandle& handle : handles) {
    if (tabs::TabInterface* const tab = handle.Get()) {
      tabs.push_back(tab);
    }
  }
  return tabs;
}

// Opens a new tab after all others. The end is given explicitly, because the
// default position can be in the middle of a group of another space.
void OpenNewTab(TabStripModel* model) {
  model->delegate()->AddTabAt(GURL(), model->count(), /*foreground=*/true);
}

// Carries the space of a restored tab until the tab is in a window.
class RestoredSpace : public content::WebContentsUserData<RestoredSpace> {
 public:
  ~RestoredSpace() override = default;

  const std::string& id() const { return id_; }

 private:
  friend class content::WebContentsUserData<RestoredSpace>;

  RestoredSpace(content::WebContents* contents, std::string id)
      : content::WebContentsUserData<RestoredSpace>(*contents),
        id_(std::move(id)) {}

  const std::string id_;

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(RestoredSpace);

}  // namespace

void RegisterProfilePrefs(PrefRegistrySimple* registry) {
  registry->RegisterListPref(kSpacesPref);
  registry->RegisterDictionaryPref(kPinsPref);
  registry->RegisterStringPref(kLastShownPref, std::string());
}

// static
SpaceList* SpaceList::Get(content::BrowserContext* context) {
  static const char kUserDataKey = 0;

  Profile* const profile = Profile::FromBrowserContext(context);
  if (!profile || !profile->IsRegularProfile()) {
    return nullptr;
  }

  if (!profile->GetUserData(&kUserDataKey)) {
    profile->SetUserData(&kUserDataKey, std::make_unique<SpaceList>(profile));
  }
  return static_cast<SpaceList*>(profile->GetUserData(&kUserDataKey));
}

SpaceList::SpaceList(Profile* profile) : profile_(profile) {
  for (const base::Value& value : profile_->GetPrefs()->GetList(kSpacesPref)) {
    const base::DictValue* const dict = value.GetIfDict();
    const std::string* const id = dict ? dict->FindString(kIdKey) : nullptr;
    const std::string* const name = dict ? dict->FindString(kNameKey) : nullptr;
    if (!id || id->empty() || !name || Find(*id)) {
      continue;
    }

    const std::string* const icon = dict->FindString(kIconKey);
    const base::DictValue* const theme = dict->FindDict(kThemeKey);
    const std::string* const scene = dict->FindString(kNewTabKey);
    spaces_.push_back(
        {.id = *id,
         .name = base::UTF8ToUTF16(*name),
         .icon = icon ? *icon : std::string(),
         .theme = theme ? Theme::FromValue(*theme) : Theme(),
         .new_tab = {
             .scene = scene ? base::UTF8ToUTF16(*scene) : std::u16string(),
             .dimming = std::clamp(
                 static_cast<float>(
                     dict->FindDouble(kNewTabDimmingKey).value_or(0)),
                 0.0f, 1.0f),
             .plain_color =
                 std::clamp(dict->FindInt(kNewTabColorKey)
                                .value_or(Theme::kDefaultPlainColor),
                            0, Theme::kPlainHues * Theme::kPlainShades - 1)}});
  }

  if (spaces_.empty()) {
    spaces_.push_back({.id = base::Uuid::GenerateRandomV4().AsLowercaseString(),
                       .name = u"Personal"});
    Save();
  }
  const std::string& last_shown =
      profile_->GetPrefs()->GetString(kLastShownPref);
  last_shown_ = Find(last_shown) ? last_shown : spaces_.front().id;

  // Forget the pins that are gone.
  auto pins = helium_pins::PinList::FromPref(
      profile_->GetPrefs()->GetList(prefs::kPinnedTabs));
  std::vector<std::string> gone;
  for (const auto [pin, space] : profile_->GetPrefs()->GetDict(kPinsPref)) {
    if (pins.Find(pin) == pins.end()) {
      gone.push_back(pin);
    }
  }
  if (!gone.empty()) {
    ScopedDictPrefUpdate update(profile_->GetPrefs(), kPinsPref);
    for (const std::string& pin : gone) {
      update->Remove(pin);
    }
  }
}

SpaceList::~SpaceList() = default;

const Space* SpaceList::Find(const std::string& id) const {
  const auto it = std::ranges::find(spaces_, id, &Space::id);
  return it == spaces_.end() ? nullptr : &*it;
}

void SpaceList::SetLastShown(const std::string& id) {
  last_shown_ = id;
  profile_->GetPrefs()->SetString(kLastShownPref, id);
}

std::string SpaceList::Add() {
  const std::string id = base::Uuid::GenerateRandomV4().AsLowercaseString();
  const size_t color = (spaces_.size() - 1) % kNewSpaceColors.size();
  spaces_.push_back({.id = id,
                     .name = u"New space",
                     .theme = {.colors = {kNewSpaceColors[color]}}});
  Save();
  SaveTabs();
  NotifyChanged();
  return id;
}

void SpaceList::Update(const Space& space, bool save) {
  const auto it = std::ranges::find(spaces_, space.id, &Space::id);
  if (it == spaces_.end()) {
    return;
  }

  *it = space;
  if (save) {
    Save();
    NotifyChanged();
  } else {
    observers_.Notify(&Observer::OnLookPreviewed);
  }
}

void SpaceList::Move(const std::string& id, int offset) {
  const auto it = std::ranges::find(spaces_, id, &Space::id);
  const int from = it - spaces_.begin();
  const int to = from + offset;
  if (it == spaces_.end() || to < 0 || to >= static_cast<int>(spaces_.size())) {
    return;
  }

  std::swap(spaces_[from], spaces_[to]);
  Save();
  NotifyChanged();
}

void SpaceList::Remove(const std::string& id) {
  const auto it = std::ranges::find(spaces_, id, &Space::id);
  if (it == spaces_.end() || spaces_.size() == 1) {
    return;
  }

  const std::string heir =
      (it == spaces_.begin() ? std::next(it) : std::prev(it))->id;
  spaces_.erase(it);
  if (last_shown_ == id) {
    SetLastShown(heir);
  }

  for (auto& [tab, space] : tab_spaces_) {
    if (space == id) {
      space = heir;
    }
  }

  ScopedDictPrefUpdate pins(profile_->GetPrefs(), kPinsPref);
  for (auto [pin, space] : *pins) {
    if (space.is_string() && space.GetString() == id) {
      space = base::Value(heir);
    }
  }

  Save();
  SaveTabs();
  NotifyChanged();
}

const std::string* SpaceList::SpaceOf(const tabs::TabInterface* tab) const {
  return base::FindOrNull(tab_spaces_, GetKey(tab));
}

bool SpaceList::IsEssential(const tabs::TabInterface* tab) const {
  const std::string* const space = SpaceOf(tab);
  return space && *space == kEssentials;
}

void SpaceList::SetSpaceOf(tabs::TabInterface* tab, const std::string& id) {
  std::string& space = tab_spaces_[GetKey(tab)];
  if (space == id) {
    return;
  }

  const bool is_essential_changed =
      (space == kEssentials) != (id == kEssentials);
  space = id;

  SessionService* const session_service =
      SessionServiceFactory::GetForProfileIfExisting(profile_);
  BrowserWindowInterface* const browser = tab->GetBrowserWindowInterface();
  if (session_service && browser &&
      (spaces_.size() > 1 || is_essential_changed)) {
    session_service->AddTabExtraData(
        browser->GetSessionID(),
        sessions::SessionTabHelper::IdForTab(tab->GetContents()), kSessionKey,
        id);
  }
  if (is_essential_changed) {
    observers_.Notify(&Observer::OnPinChanged, tab);
  }
  SavePin(tab);
}

void SpaceList::SavePin(tabs::TabInterface* tab) {
  const auto* const pin = helium_pins::HeliumPinsTabController::From(tab);
  if (!pin || !pin->IsLinkedPin() || !SpaceOf(tab)) {
    return;
  }

  const std::string id = *SpaceOf(tab);
  const std::string* const saved =
      profile_->GetPrefs()->GetDict(kPinsPref).FindString(pin->pin_id());
  if (saved && *saved == id) {
    return;
  }

  // A pin has a tab in each window.
  ScopedDictPrefUpdate(profile_->GetPrefs(), kPinsPref)->Set(pin->pin_id(), id);
  for (const auto& [model, window] : GetWindows()) {
    for (tabs::TabInterface* copy : *model) {
      const auto* const other =
          helium_pins::HeliumPinsTabController::From(copy);
      if (copy != tab && other && other->pin_id() == pin->pin_id()) {
        SetSpaceOf(copy, id);
        observers_.Notify(&Observer::OnPinChanged, copy);
      }
    }
  }
}

void SpaceList::Forget(const tabs::TabInterface* tab) {
  tab_spaces_.erase(GetKey(tab));
}

void SpaceList::ForgetClosedTabs() {
  std::erase_if(tab_spaces_, [](const auto& entry) {
    return !tabs::TabHandle(entry.first).Get();
  });
}

void SpaceList::LinkPin(tabs::TabInterface* tab, const std::string& pin_id) {
  const std::string* const pin_space =
      profile_->GetPrefs()->GetDict(kPinsPref).FindString(pin_id);
  if (pin_space && (*pin_space == kEssentials || Find(*pin_space))) {
    SetSpaceOf(tab, std::string(*pin_space));
  } else if (const std::string* const tab_space = SpaceOf(tab)) {
    ScopedDictPrefUpdate(profile_->GetPrefs(), kPinsPref)
        ->Set(pin_id, *tab_space);
  }
  observers_.Notify(&Observer::OnPinChanged, tab);
}

void SpaceList::NotifyChanged() {
  observers_.Notify(&Observer::OnSpacesChanged);
}

void SpaceList::Save() {
  base::ListValue list;
  for (const Space& space : spaces_) {
    list.Append(base::DictValue()
                    .Set(kIdKey, space.id)
                    .Set(kNameKey, base::UTF16ToUTF8(space.name))
                    .Set(kIconKey, space.icon)
                    .Set(kThemeKey, space.theme.ToValue())
                    .Set(kNewTabKey, base::UTF16ToUTF8(space.new_tab.scene))
                    .Set(kNewTabDimmingKey, space.new_tab.dimming)
                    .Set(kNewTabColorKey, space.new_tab.plain_color));
  }
  profile_->GetPrefs()->SetList(kSpacesPref, std::move(list));
}

void SpaceList::SaveTabs() {
  if (SessionService* const session_service =
          SessionServiceFactory::GetForProfileIfExisting(profile_)) {
    session_service->ResetFromCurrentBrowsers();
  }
}

// static
WindowSpaces* WindowSpaces::Get(const TabStripModel* model) {
  return base::FindPtrOrNull(GetWindows(), model);
}

// static
WindowSpaces* WindowSpaces::Of(const tabs::TabInterface* tab) {
  const BrowserWindowInterface* const browser =
      tab->GetBrowserWindowInterface();
  return browser ? Get(browser->GetTabStripModel()) : nullptr;
}

WindowSpaces::WindowSpaces(BrowserWindowInterface* browser,
                           SpaceList* list,
                           Delegate* delegate)
    : model_(browser->GetTabStripModel()), list_(list), delegate_(delegate) {
  list_->ForgetClosedTabs();
  // New windows open in the space that the user is in.
  const BrowserWindowInterface* const last_browser =
      GetLastActiveBrowserWindowInterfaceWithAnyProfile();
  const WindowSpaces* const last_window =
      last_browser ? Get(last_browser->GetTabStripModel()) : nullptr;
  active_ = last_window && last_window->list_ == list_ ? last_window->active()
                                                       : list_->last_shown();
  if (!model_->empty()) {
    // The tabs were at the top until now.
    const auto adopt = [this](tabs::TabInterface* tab) {
      if (!list_->SpaceOf(tab)) {
        Adopt(tab, /*is_first=*/false);
      }
    };
    tabs::TabInterface* const active_tab = model_->GetActiveTab();
    adopt(active_tab);
    if (!list_->IsEssential(active_tab)) {
      active_ = *list_->SpaceOf(active_tab);
    }
    std::ranges::for_each(*model_, adopt);
  }
  shown_ = active_;

  GetWindows()[model_] = this;
  model_->AddObserver(this);
  list_observation_.Observe(list_);
}

WindowSpaces::~WindowSpaces() {
  GetWindows().erase(model_);
}

void WindowSpaces::SwitchTo(const std::string& id) {
  if (id == active_ || !list_->Find(id)) {
    return;
  }

  const int index = FindTabToShow(id);
  SetActive(id);
  if (index == TabStripModel::kNoTab) {
    OpenNewTab(model_);
  } else {
    model_->ActivateTabAt(index);
  }
}

void WindowSpaces::MoveTabs(const std::vector<tabs::TabInterface*>& tabs,
                            const std::string& id) {
  if (tabs.empty() || !list_->Find(id)) {
    return;
  }

  for (tabs::TabInterface* tab : tabs) {
    list_->SetSpaceOf(tab, id);
  }
  // This takes a picture of the old page, which slides away. So it comes before
  // anything that changes that page.
  if (std::ranges::contains(tabs, model_->GetActiveTab())) {
    SyncToActiveTab();
  } else {
    model_->ActivateTabAt(model_->GetIndexOfTab(tabs.front()));
  }

  // A group is in one space, so tabs that move without the rest of their group
  // leave it.
  std::vector<int> ungrouped;
  for (tabs::TabInterface* tab : tabs) {
    if (!tab->GetGroup()) {
      continue;
    }
    const gfx::Range group =
        model_->group_model()->GetTabGroup(*tab->GetGroup())->ListTabs();
    for (size_t i = group.start(); i < group.end(); ++i) {
      if (!std::ranges::contains(tabs, model_->GetTabAtIndex(i))) {
        ungrouped.push_back(model_->GetIndexOfTab(tab));
        break;
      }
    }
  }
  if (!ungrouped.empty()) {
    model_->RemoveFromGroup(ungrouped);
  }
}

void WindowSpaces::MoveGroup(const tab_groups::TabGroupId& group,
                             const std::string& id) {
  if (!list_->Find(id)) {
    return;
  }

  const gfx::Range tabs = model_->group_model()->GetTabGroup(group)->ListTabs();
  for (size_t i = tabs.start(); i < tabs.end(); ++i) {
    list_->SetSpaceOf(model_->GetTabAtIndex(i), id);
  }
  SyncToActiveTab();
  list_->NotifyChanged();
}

std::vector<tabs::TabInterface*> WindowSpaces::GetLooseTabs() const {
  std::vector<tabs::TabInterface*> tabs;
  for (tabs::TabInterface* tab : *model_) {
    if (!tab->IsPinned() && !tab->GetGroup() && !IsHidden(tab)) {
      tabs.push_back(tab);
    }
  }
  return tabs;
}

void WindowSpaces::CloseLooseTabs() {
  const std::vector<tabs::TabInterface*> closing = GetLooseTabs();
  std::vector<tabs::TabHandle> handles;
  for (const tabs::TabInterface* tab : closing) {
    handles.push_back(tab->GetHandle());
  }

  // Go to a tab that stays first. Otherwise, each of the others would be
  // activated, and maybe loaded, before it's closed as well.
  if (std::ranges::contains(closing, model_->GetActiveTab())) {
    const int index = FindTabToShow(active_, closing);
    if (index == TabStripModel::kNoTab) {
      OpenNewTab(model_);
    } else {
      model_->ActivateTabAt(index);
    }
  }
  for (const tabs::TabHandle& handle : handles) {
    if (tabs::TabInterface* const tab = handle.Get()) {
      model_->CloseWebContentsAt(model_->GetIndexOfTab(tab),
                                 TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
    }
  }
}

int WindowSpaces::CountEssentials() const {
  int count = 0;
  for (int i = 0; i < model_->IndexOfFirstNonPinnedTab(); ++i) {
    count += list_->IsEssential(model_->GetTabAtIndex(i)) ? 1 : 0;
  }
  return count;
}

void WindowSpaces::AddEssentials(const std::vector<tabs::TabInterface*>& tabs) {
  std::vector<int> unpinned;
  for (tabs::TabInterface* tab : tabs) {
    list_->SetSpaceOf(tab, kEssentials);
    if (!tab->IsPinned()) {
      unpinned.push_back(model_->GetIndexOfTab(tab));
    }
  }
  std::ranges::sort(unpinned);
  model_->SetTabsPinned(unpinned, true);

  // Essentials come before all other pins.
  int target = 0;
  for (int i = 0; i < model_->IndexOfFirstNonPinnedTab(); ++i) {
    tabs::TabInterface* const tab = model_->GetTabAtIndex(i);
    if (!list_->IsEssential(tab)) {
      continue;
    }
    if (i != target) {
      if (const auto split = tab->GetSplit()) {
        const int size = model_->GetSplitData(*split)->ListTabs().size();
        model_->MoveSplitTo(*split, target, /*pinned=*/true, std::nullopt);
        target += size - 1;
        i += size - 1;
      } else {
        model_->MoveWebContentsAt(i, target, /*select_after_move=*/false);
      }
    }
    ++target;
  }
  SyncToActiveTab();
}

bool WindowSpaces::IsHidden(const tabs::TabInterface* tab) const {
  const std::string* const space = list_->SpaceOf(tab);
  return space && *space != active_ && *space != kEssentials;
}

bool WindowSpaces::IsHiddenInSidebar(const tabs::TabInterface* tab) const {
  const std::string* const space = list_->SpaceOf(tab);
  return space && *space != shown_ && *space != kEssentials;
}

void WindowSpaces::OnTabStripModelChanged(
    TabStripModel* model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (change.type() == TabStripModelChange::kInserted) {
    const auto& inserted = change.GetInsert()->contents;
    for (const auto& contents : inserted) {
      Adopt(contents.tab, model_->count() == static_cast<int>(inserted.size()));
    }
    if (std::ranges::any_of(inserted, [this](const auto& contents) {
          return IsHiddenInSidebar(contents.tab);
        })) {
      delegate_->HiddenTabsAdded();
    }
  } else if (change.type() == TabStripModelChange::kRemoved) {
    for (const auto& contents : change.GetRemove()->contents) {
      if (contents.tab_detach_reason ==
          tabs::TabInterface::DetachReason::kDelete) {
        list_->Forget(contents.tab);
      }
    }
  }

  if (selection.active_tab_changed()) {
    tabs::TabInterface* const tab = model_->GetActiveTab();
    if (is_changing_split_ && tab && !list_->IsEssential(tab)) {
      list_->SetSpaceOf(tab, active_);
    }
    SyncToActiveTab();
  }
  delegate_->TabsChanged();
}

void WindowSpaces::TabGroupedStateChanged(
    TabStripModel* model,
    std::optional<tab_groups::TabGroupId> old_group,
    std::optional<tab_groups::TabGroupId> new_group,
    tabs::TabInterface* tab,
    int index) {
  if (!new_group || !model_->group_model()->ContainsTabGroup(*new_group)) {
    return;
  }

  // Tabs that join a group follow it into its space.
  const gfx::Range tabs =
      model_->group_model()->GetTabGroup(*new_group)->ListTabs();
  for (size_t i = tabs.start(); i < tabs.end(); ++i) {
    tabs::TabInterface* const other = model_->GetTabAtIndex(i);
    const std::string* const space = list_->SpaceOf(other);
    if (other != tab && space) {
      list_->SetSpaceOf(tab, std::string(*space));
      SyncToActiveTab();
      return;
    }
  }
}

void WindowSpaces::OnSplitTabChanged(const SplitTabChange& change) {
  if (change.type == SplitTabChange::Type::kRemoved) {
    is_changing_split_ = change.GetRemovedChange()->reason() ==
                         SplitTabChange::SplitTabRemoveReason::kSplitTabUpdated;
  }
  if (change.type != SplitTabChange::Type::kAdded) {
    return;
  }
  is_changing_split_ = false;

  // Both sides of a split are in the same place. The splits of a session that
  // is being restored are already, in any space. Others go to the essentials if
  // one side is there, or else to the space of the active tab.
  const auto& tabs = change.GetAddedChange()->tabs();
  const auto is_apart = [this](const auto& side, const auto& other) {
    const std::string* const space = list_->SpaceOf(side.first);
    const std::string* const other_space = list_->SpaceOf(other.first);
    return !space || !other_space || *space != *other_space;
  };
  if (std::ranges::adjacent_find(tabs, is_apart) == tabs.end()) {
    return;
  }
  const bool is_essential = std::ranges::any_of(tabs, [this](const auto& side) {
    return side.first->IsPinned() && list_->IsEssential(side.first);
  });
  for (const auto& [tab, index] : tabs) {
    list_->SetSpaceOf(tab, is_essential ? kEssentials : active_);
  }
}

void WindowSpaces::OnTabPinnedStateChanged(tabs::TabInterface* tab, int index) {
  if (tab->IsPinned()) {
    // A drag that is canceled can put a pin back.
    list_->SavePin(tab);
  } else if (list_->IsEssential(tab)) {
    list_->SetSpaceOf(tab, active_);
  }
  delegate_->PinChanged(tab);
}

void WindowSpaces::OnSpacesChanged() {
  if (!list_->Find(active_)) {
    const tabs::TabInterface* const tab = model_->GetActiveTab();
    const std::string* const space = tab ? list_->SpaceOf(tab) : nullptr;
    SetActive(space && *space != kEssentials ? std::string(*space)
                                             : list_->last_shown());
  }
  delegate_->SpacesChanged();
}

void WindowSpaces::OnLookPreviewed() {
  delegate_->LookPreviewed();
}

void WindowSpaces::OnPinChanged(tabs::TabInterface* tab) {
  if (tab->GetBrowserWindowInterface() &&
      tab->GetBrowserWindowInterface()->GetTabStripModel() == model_) {
    delegate_->PinChanged(tab);
  }
}

void WindowSpaces::Adopt(tabs::TabInterface* tab, bool is_first) {
  if (const RestoredSpace* const restored =
          RestoredSpace::FromWebContents(tab->GetContents())) {
    const std::string id = restored->id();
    tab->GetContents()->RemoveUserData(RestoredSpace::UserDataKey());
    if (id == kEssentials ? tab->IsPinned() : list_->Find(id) != nullptr) {
      list_->SetSpaceOf(tab, id);
      return;
    }
  }

  // Tabs open in the space that is shown. Only a tab that is dragged out to a
  // window of its own takes its space with it.
  if (!is_first || !list_->SpaceOf(tab) ||
      (list_->IsEssential(tab) && !tab->IsPinned())) {
    list_->SetSpaceOf(tab, active_);
  }
}

int WindowSpaces::FindTabToShow(
    const std::string& id,
    const std::vector<tabs::TabInterface*>& except) const {
  const tabs::TabHandle* const last = base::FindOrNull(last_tabs_, id);
  int best = TabStripModel::kNoTab;
  base::Time best_time;
  int i = -1;
  for (tabs::TabInterface* tab : *model_) {
    ++i;
    const std::string* const space = list_->SpaceOf(tab);
    // An essential is only shown if it was the last tab there.
    const bool is_last = last && *last == tab->GetHandle();
    if (!space || !(*space == id || (is_last && *space == kEssentials)) ||
        std::ranges::contains(except, tab) ||
        (tab->GetGroup() && model_->IsGroupCollapsed(*tab->GetGroup())) ||
        (tab->IsPinned() && helium_pins::WouldShowHibernatedPin(*model_, i))) {
      continue;
    }

    if (is_last) {
      return i;
    }

    const base::Time time = tab->GetContents()->GetLastActiveTime();
    if (best == TabStripModel::kNoTab || time > best_time) {
      best = i;
      best_time = time;
    }
  }
  return best;
}

void WindowSpaces::SetActive(const std::string& id) {
  delegate_->WillSwitchSpace(id);
  active_ = id;
  shown_ = id;
  list_->SetLastShown(id);
  delegate_->DidSwitchSpace();
}

void WindowSpaces::SyncToActiveTab() {
  tabs::TabInterface* const tab = model_->GetActiveTab();
  const std::string* const space = tab ? list_->SpaceOf(tab) : nullptr;
  if (!space) {
    return;
  }

  // The window stays in its space while it shows an essential.
  const std::string id = *space == kEssentials ? active_ : *space;
  last_tabs_[id] = tab->GetHandle();
  if (id != active_) {
    SetActive(id);
  }
}

// static
std::unique_ptr<MoveToSpaceMenu> MoveToSpaceMenu::Create(
    TabStripModel* model,
    const std::vector<tabs::TabHandle>& tabs) {
  WindowSpaces* const spaces = WindowSpaces::Get(model);
  return spaces && spaces->list().spaces().size() > 1 &&
                 std::ranges::none_of(
                     tabs,
                     [&](const tabs::TabHandle& handle) {
                       return spaces->list().IsEssential(handle.Get());
                     })
             ? std::make_unique<MoveToSpaceMenu>(model, tabs)
             : nullptr;
}

MoveToSpaceMenu::MoveToSpaceMenu(TabStripModel* model,
                                 const std::vector<tabs::TabHandle>& tabs)
    : ui::SimpleMenuModel(this), model_(model), tabs_(tabs) {
  WindowSpaces* const spaces = WindowSpaces::Get(model);
  for (const Space& space : spaces->list().spaces()) {
    if (space.id != spaces->active()) {
      AddItem(kMinMoveToSpaceCommandId + ids_.size(), space.name);
      ids_.push_back(space.id);
    }
  }
}

MoveToSpaceMenu::~MoveToSpaceMenu() = default;

void MoveToSpaceMenu::ExecuteCommand(int command_id, int event_flags) {
  if (WindowSpaces* const spaces = WindowSpaces::Get(model_)) {
    spaces->MoveTabs(GetTabs(tabs_),
                     ids_[command_id - kMinMoveToSpaceCommandId]);
  }
}

void AddEssentialsItem(ui::SimpleMenuModel* menu, TabStripModel* model) {
  if (const WindowSpaces* const spaces = WindowSpaces::Get(model)) {
    menu->AddItem(kAddEssentialsCommandId, u"Add to Essentials");
    menu->SetMinorText(menu->GetItemCount() - 1,
                       base::NumberToString16(spaces->CountEssentials()) +
                           u" / " + base::NumberToString16(kMaxEssentials));
  }
}

bool CanAddEssentials(TabStripModel* model,
                      const std::vector<tabs::TabHandle>& tabs) {
  const WindowSpaces* const spaces = WindowSpaces::Get(model);
  return spaces && spaces->CountEssentials() + tabs.size() <= kMaxEssentials;
}

void AddEssentials(TabStripModel* model,
                   const std::vector<tabs::TabHandle>& tabs) {
  if (WindowSpaces* const spaces = WindowSpaces::Get(model)) {
    spaces->AddEssentials(GetTabs(tabs));
  }
}

bool IsTabHidden(const TabStripModel* model, const tabs::TabInterface* tab) {
  const WindowSpaces* const spaces = WindowSpaces::Get(model);
  return spaces && tab && spaces->IsHidden(tab);
}

const Backdrop* GetBackdrop(const TabStripModel* model) {
  const WindowSpaces* const spaces = WindowSpaces::Get(model);
  return spaces ? spaces->GetBackdrop() : nullptr;
}

bool IsNewTabClear(const content::WebContents* contents) {
  const auto* const tab = tabs::TabInterface::MaybeGetFromContents(contents);
  // New tabs start to load before they are in a window.
  const BrowserWindowInterface* const browser =
      tab ? tab->GetBrowserWindowInterface()
          : GetLastActiveBrowserWindowInterfaceWithAnyProfile();
  const WindowSpaces* const spaces =
      browser ? WindowSpaces::Get(browser->GetTabStripModel()) : nullptr;
  return spaces && spaces->HasScenery();
}

bool CustomizeNewTab(const tabs::TabInterface* tab) {
  WindowSpaces* const spaces = WindowSpaces::Of(tab);
  if (spaces) {
    spaces->ChooseScenery();
  }
  return spaces;
}

bool IsTile(const tabs::TabInterface* tab) {
  WindowSpaces* const spaces = WindowSpaces::Of(tab);
  return tab->IsPinned() && (!spaces || spaces->list().IsEssential(tab));
}

void SetEssential(tabs::TabInterface* tab, bool is_essential) {
  WindowSpaces* const spaces = WindowSpaces::Of(tab);
  if (spaces && spaces->list().IsEssential(tab) != is_essential) {
    spaces->list().SetSpaceOf(tab,
                              is_essential ? kEssentials : spaces->active());
  }
}

bool SleepsWhenClosed(tabs::TabInterface* tab) {
  return helium_pins::IsPersistentPin(tab) &&
         !helium_pins::IsHibernated(tab->GetContents());
}

bool CloseSleepingPin(TabStripModel* model, const tabs::TabInterface* tab) {
  if (!WindowSpaces::Get(model) || !tab->IsPinned() || IsTile(tab) ||
      tab->IsSplit() || !helium_pins::IsHibernated(tab->GetContents())) {
    return false;
  }

  model->SetTabsPinned({model->GetIndexOfTab(tab)}, false);
  model->CloseWebContentsAt(model->GetIndexOfTab(tab),
                            TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
  return true;
}

bool IsAwayFromPin(tabs::TabInterface* tab) {
  return tab->IsPinned() && !IsTile(tab) &&
         helium_pins::CanReturnToPinnedUrl(tab) &&
         !helium_pins::GetPinnableUrl(tab->GetContents())
              .EqualsIgnoringRef(helium_pins::HeliumPinsTabController::From(tab)
                                     ->pinned_url());
}

void KeepSpaceOpen(TabStripModel* model,
                   const std::vector<tabs::TabHandle>& closing_tabs) {
  const WindowSpaces* const spaces = WindowSpaces::Get(model);
  if (!spaces) {
    return;
  }

  bool has_hidden_tabs = false;
  int i = -1;
  for (const tabs::TabInterface* tab : *model) {
    ++i;
    if (spaces->IsHidden(tab)) {
      has_hidden_tabs = true;
    } else if (!std::ranges::contains(closing_tabs, tab->GetHandle()) &&
               !(tab->IsPinned() &&
                 helium_pins::WouldShowHibernatedPin(*model, i))) {
      return;
    }
  }

  if (has_hidden_tabs) {
    OpenNewTab(model);
  }
}

void OnPinLinked(tabs::TabInterface* tab, const std::string& pin_id) {
  SpaceList* const list =
      SpaceList::Get(tab->GetContents()->GetBrowserContext());
  if (list && !pin_id.empty()) {
    list->LinkPin(tab, pin_id);
  }
}

std::map<std::string, std::string> GetSessionExtraData(
    content::WebContents* contents) {
  // Windows with their tabs at the top don't use this, but they keep it for
  // when the tabs move back to the sidebar.
  if (const RestoredSpace* const restored =
          RestoredSpace::FromWebContents(contents)) {
    return {{kSessionKey, restored->id()}};
  }

  const auto* const tab = tabs::TabInterface::MaybeGetFromContents(contents);
  const SpaceList* const list = SpaceList::Get(contents->GetBrowserContext());
  const std::string* const space = tab && list ? list->SpaceOf(tab) : nullptr;
  if (!space || (list->spaces().size() == 1 && *space != kEssentials)) {
    return {};
  }
  return {{kSessionKey, *space}};
}

void StashRestoredState(content::WebContents* contents,
                        const std::map<std::string, std::string>& extra_data) {
  if (const std::string* const id = base::FindOrNull(extra_data, kSessionKey)) {
    RestoredSpace::CreateForWebContents(contents, *id);
  }
}

void OnGroupReopened(TabStripModel* model,
                     const std::optional<tab_groups::TabGroupId>& group,
                     const std::map<std::string, std::string>& extra_data) {
  WindowSpaces* const spaces = WindowSpaces::Get(model);
  const std::string* const id = base::FindOrNull(extra_data, kSessionKey);
  if (spaces && group && id) {
    spaces->MoveGroup(*group, *id);
  }
}

}  // namespace loft
