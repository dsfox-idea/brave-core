/* Copyright (c) 2023 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_UI_TABS_SHARED_PINNED_TAB_SERVICE_H_
#define BRAVE_BROWSER_UI_TABS_SHARED_PINNED_TAB_SERVICE_H_

#include <memory>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/profiles/profile_observer.h"
#include "chrome/browser/ui/browser_window/public/browser_collection_observer.h"
#include "chrome/browser/ui/tabs/tab_data.h"
#include "chrome/browser/ui/tabs/tab_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/prefs/pref_member.h"

class Browser;
class Profile;
class BrowserWindowInterface;
class BrowserCollection;

// Growser-gh15
namespace content {
class WebContents;
}  // namespace content

namespace brave_tabs {

// Returns the live pin for a placeholder, or the supplied contents otherwise.
content::WebContents* ResolveSharedPinnedTab(content::WebContents* contents);

}  // namespace brave_tabs

// SharedPinnedTabService observes pinned tabs and synchronizes it to all
// windows with the same profile. When a pinned tab in a window is activated,
// the pinned tab's web contents could be replaced with a web contents that
// user was interacting with in another window. i.e. This service will make
// pinned tabs to share a single web contents instance.
// This service will be created when profile is created, so we don't have to
// create this explicitly.
class SharedPinnedTabService : public KeyedService,
                               public BrowserCollectionObserver,
                               public TabStripModelObserver,
                               public ProfileObserver {
 public:
  struct PinnedTabData {
    tabs::TabData renderer_data;
    raw_ptr<content::WebContents, DanglingUntriaged> shared_contents = nullptr;
    raw_ptr<TabStripModel> contents_owner_model = nullptr;
  };

  explicit SharedPinnedTabService(Profile* profile);
  SharedPinnedTabService(const SharedPinnedTabService&) = delete;
  SharedPinnedTabService& operator=(const SharedPinnedTabService&) = delete;
  ~SharedPinnedTabService() override;

  // There are two types of contents for pinned tabs. "Shared contents" is a
  // single instance contents for a pinned tab shared across multiple windows.
  // "Dummy contents" is a empty contents used as a placeholder for inactive
  // windows.
  bool IsSharedContents(content::WebContents* contents) const;
  bool IsDummyContents(content::WebContents* contents) const;

  // Returns nullptr if it's not dummy contents or the data isn't ready yet.
  const tabs::TabData* GetTabDataForDummyContents(
      int index,
      content::WebContents* maybe_dummy_contents);

  void TabDraggingEnded(BrowserWindowInterface* browser);

  // Returns true if the browser will be closed by this method. If true,
  // Browser::OnWindowClosing() should not proceed, as TabStrip::Empty() will
  // be invoked again.
  [[nodiscard]] bool BrowserClosing(TabStripModel* tab_strip_model);

  // KeyedService:
  void Shutdown() override;

  // BrowserCollectionObserver:
  void OnBrowserCreated(BrowserWindowInterface* browser) override;
  void OnBrowserActivated(BrowserWindowInterface* browser) override;
  void OnBrowserClosed(BrowserWindowInterface* browser) override;

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;
  void OnTabPinnedStateChanged(tabs::TabInterface* tab, int index) override;
  void OnTabChangedAt(tabs::TabInterface* tab,
                      TabChangeType change_type) override;
  void OnTabBlockedStateChanged(tabs::TabInterface* tab) override;

  // ProfileWillBeDestroyed;
  void OnProfileWillBeDestroyed(Profile* profile) override;

 private:
  void OnTabAdded(TabStripModel* tab_strip_model,
                  const TabStripModelChange::Insert* insert);
  // Growser-gh15
  void OnTabReplaced(const TabStripModelChange::Replace& replace);
  void OnTabMoved(TabStripModel* tab_strip_model,
                  const TabStripModelChange::Move* move);
  void OnTabRemoved(TabStripModel* tab_strip_model,
                    const TabStripModelChange::Remove* remove);
  void OnActiveTabChanged(TabStripModel* tab_strip_model);

  void OnTabUnpinned(TabStripModel* tab_strip_model,
                     base::WeakPtr<content::WebContents> contents,
                     int index);

  void SynchronizeNewPinnedTab(int index);
  void SynchronizeDeletedPinnedTab(int index);
  void SynchronizeMovedPinnedTab(int from, int to);
  void SynchronizeNewBrowser(BrowserWindowInterface* browser);

  // Growser-gh12
  void MoveSelectedSharedTab(base::WeakPtr<BrowserWindowInterface> browser,
                             base::WeakPtr<content::WebContents> selected);
  void MoveSharedWebContentsToBrowser(BrowserWindowInterface* browser,
                                      int index,
                                      bool is_last_closing_browser = false);

  void OnSharedPinnedTabPrefChanged();
  void OnSharedPinnedTabEnabled();
  void OnSharedPinnedTabDisabled();

  std::unique_ptr<content::WebContents> CreateDummyWebContents(
      content::WebContents* shared_contents);

  bool IsBrowserInTabDragging(BrowserWindowInterface* browser) const;

  raw_ptr<Profile> profile_;

  base::flat_set<raw_ptr<BrowserWindowInterface>> browsers_;
  // Growser-gh77: windows that have not been synchronized yet. A window is
  // synchronized once, on its first activation; after that the tab strip
  // observers keep it in step. Synchronizing on every activation re-added
  // pins whose unpin was still a posted task.
  base::flat_set<raw_ptr<BrowserWindowInterface>> unsynchronized_browsers_;
  raw_ptr<BrowserWindowInterface> last_active_browser_ = nullptr;

  base::flat_set<raw_ptr<BrowserWindowInterface>> closing_browsers_;
  base::flat_set<std::unique_ptr<content::WebContents>>
      cached_shared_contentses_from_closing_browser_;
  base::flat_set<raw_ptr<BrowserWindowInterface>> in_tab_dragging_browsers_;

  // This data is ordered in the actual pinned tab order.
  std::vector<PinnedTabData> pinned_tab_data_;

  raw_ptr<TabStripModel> change_source_model_ = nullptr;

  bool profile_will_be_destroyed_ = false;

  base::ScopedObservation<Profile, ProfileObserver> profile_observation_{this};

  base::ScopedObservation<BrowserCollection, BrowserCollectionObserver>
      browser_collection_observation_{this};

  BooleanPrefMember shared_pinned_tab_enabled_;

  base::WeakPtrFactory<SharedPinnedTabService> weak_ptr_factory_{this};
};

#endif  // BRAVE_BROWSER_UI_TABS_SHARED_PINNED_TAB_SERVICE_H_
