/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_UI_VIEWS_SIDEBAR_SIDEBAR_PINNED_TABS_VIEW_H_
#define BRAVE_BROWSER_UI_VIEWS_SIDEBAR_SIDEBAR_PINNED_TABS_VIEW_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/task/cancelable_task_tracker.h"
#include "brave/browser/ui/views/sidebar/sidebar_item_drag_context.h"
#include "brave/browser/ui/views/sidebar/sidebar_pinned_tab_view.h"
#include "brave/components/containers/buildflags/buildflags.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/prefs/pref_member.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/view.h"

#if BUILDFLAG(ENABLE_CONTAINERS)
#include "brave/components/containers/core/browser/containers_service_observer.h"

namespace containers {
class ContainersService;
}  // namespace containers
#endif

class BrowserWindowInterface;
class BraveTabStrip;
class GURL;
class SidebarButtonView;
class Tab;

namespace ui {
class Event;
}

namespace favicon_base {
struct FaviconImageResult;
}

namespace gfx {
class Image;
}

namespace image_fetcher {
struct RequestMetadata;
}

// The pinned tabs the sidebar hosts, at the top of the sidebar.
//
// The block hosts as many pinned tabs as fit by height and no more: entries
// keep a fixed height and are never squeezed to let one more in. Whatever does
// not fit stays on the tab strip, and the count is republished on every layout,
// so resizing the window moves entries between the two surfaces on its own.
//
// Growser: with horizontal tabs, it still hosts pins while auto-hidden.
class SidebarPinnedTabsView : public views::View,
                              public TabStripModelObserver,
                              public views::ContextMenuController,
#if BUILDFLAG(ENABLE_CONTAINERS)
                              private containers::ContainersServiceObserver,
#endif
                              public SidebarPinnedTabView::DragDelegate {
  METADATA_HEADER(SidebarPinnedTabsView, views::View)

 public:
  explicit SidebarPinnedTabsView(BrowserWindowInterface* browser);
  ~SidebarPinnedTabsView() override;

  SidebarPinnedTabsView(const SidebarPinnedTabsView&) = delete;
  SidebarPinnedTabsView& operator=(const SidebarPinnedTabsView&) = delete;

  // How many pinned tabs this view is showing right now. The tab strip skips
  // exactly this many leading pinned tabs.
  int hosted_count() const { return hosted_count_; }
  bool IsEditPinBubbleVisible() const;
  views::Button* GetAddPinButtonForTesting();  // IN-TEST

  // The tab whose context menu an entry's right click opens; null when the
  // entry does not correspond to a pinned tab any more.
  Tab* GetTabForEntryForTesting(size_t entry_index);             // IN-TEST
  SidebarPinnedTabView* GetEntryForTesting(size_t entry_index);  // IN-TEST

  // Growser-165: whether the gesture in progress has become a drag. A test
  // that only looks at the model afterwards cannot say whether a drag was
  // never recognised or was recognised and dropped nowhere.
  bool IsDraggingForTesting() const { return dragging_; }  // IN-TEST

  // views::View:
  void Layout(PassKey) override;
  void OnPaintBackground(gfx::Canvas* canvas) override;
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void OnThemeChanged() override;
  void VisibilityChanged(views::View* starting_from, bool is_visible) override;

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;
  void OnTabPinnedStateChanged(tabs::TabInterface* tab, int index) override;
  // Growser-174: Chromium 153 dropped the index from this observer call.
  void OnTabChangedAt(tabs::TabInterface* tab,
                      TabChangeType change_type) override;

  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override;

  // SidebarPinnedTabView::DragDelegate:
  void OnEntryMousePressed(SidebarPinnedTabView* entry,
                           const ui::MouseEvent& event) override;
  bool OnEntryMouseDragged(SidebarPinnedTabView* entry,
                           const ui::MouseEvent& event) override;
  void OnEntryMouseReleased(SidebarPinnedTabView* entry,
                            const ui::MouseEvent& event) override;
  void OnEntryDragCancelled(SidebarPinnedTabView* entry) override;

 private:
#if BUILDFLAG(ENABLE_CONTAINERS)
  // containers::ContainersServiceObserver:
  void OnContainersListChanged() override;
#endif

  // The Tab the entry mirrors, looked up in the tab strip.
  Tab* GetTabForEntry(size_t entry_index) const;
  BraveTabStrip* GetBraveTabStrip() const;

  // Pin hosting is available with horizontal tabs and the sidebar pin setting.
  bool IsHostingEnabled() const;

  // True once the window is closing every tab it has.
  bool IsWindowClosing() const;

  // Recreates one entry per pinned tab. Cheap: pinned tabs are few, and this
  // only runs when the pinned set itself changes.
  void RebuildEntries();
  void UpdateEntry(size_t entry_index);
  gfx::ImageSkia GetPageIcon(int index) const;
  gfx::ImageSkia GetFallbackFavicon(const GURL& home);
  void OnLocalFavicon(std::string domain,
                      const favicon_base::FaviconImageResult& result);
  void FetchProxiedFavicon(std::string pin_host,
                          const std::string& lookup_host,
                          bool allow_parent_domain);
  void OnFetchedFavicon(std::string domain,
                        bool allow_parent_domain,
                        const gfx::Image& image,
                        const image_fetcher::RequestMetadata& metadata);
  void ApplyFallbackFavicon(const std::string& domain, const gfx::Image& image);
  void ShowNewPinBubble();
  std::u16string GetShortcutText(size_t entry_index) const;
  void OnEntryPressed(size_t entry_index, const ui::Event& event);
  void OnSettingChanged();
  void OnSidebarShowOptionChanged();

  // How many leading pinned tabs are assigned to the sidebar.
  int HostedCapacity() const;
  int AutoHiddenCapacity() const;
  bool IsSidebarRetractingOrAutoHidden() const;
  void PublishHostedCount(int count);

  // Growser-165: the drag, while the pointer is still in the sidebar.
  // The gap the entry would drop into, counted in visible entries, so 0 is
  // above the first and `hosted_count_` is below the last.
  std::optional<size_t> CalculateDragIndicatorIndex(const gfx::Point& p) const;
  void DrawDragIndicator(std::optional<size_t> index);
  void ClearDragIndicator();
  void ResetDrag();

  raw_ptr<BrowserWindowInterface> browser_ = nullptr;
  std::vector<raw_ptr<SidebarPinnedTabView>> entries_;
  int hosted_count_ = 0;
  std::optional<int> overflow_capacity_;
  raw_ptr<SidebarButtonView> add_pin_button_ = nullptr;
  base::WeakPtr<views::Widget> pin_bubble_;

  SidebarItemDragContext drag_context_;
  // Where the button was pressed, in this view's coordinates.
  gfx::Point press_point_;
  bool dragging_ = false;

  BooleanPrefMember show_pinned_tabs_;
  BooleanPrefMember vertical_tabs_enabled_;
  IntegerPrefMember sidebar_show_option_;

  // An empty entry represents a pending lookup or an unavailable favicon.
  base::flat_map<std::string, gfx::ImageSkia> fallback_favicons_;
  base::CancelableTaskTracker favicon_tasks_;
#if BUILDFLAG(ENABLE_CONTAINERS)
  base::ScopedObservation<containers::ContainersService,
                          containers::ContainersServiceObserver>
      containers_observation_{this};
#endif
  base::WeakPtrFactory<SidebarPinnedTabsView> weak_factory_{this};
};

#endif  // BRAVE_BROWSER_UI_VIEWS_SIDEBAR_SIDEBAR_PINNED_TABS_VIEW_H_
