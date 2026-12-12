/* Copyright (c) 2021 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include <algorithm>
#include <array>  // Growser-gh61
#include <atomic>
#include <optional>
#include <string_view>
#include <variant>  // Growser-gh15

#include "base/base64.h"  // Growser-gh61
#include "base/check.h"
#include "base/feature_list.h"  // Growser-gh92
#include "base/files/scoped_temp_dir.h"  // Growser-gh60
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"  // Growser-gh60
#include "base/functional/function_ref.h"  // Growser-gh61
#include "base/i18n/rtl.h"
#include "base/i18n/test/scoped_rtl_for_testing.h"
#include "base/memory/scoped_refptr.h"  // Growser-gh60
#include "base/memory/weak_ptr.h"
#include "base/run_loop.h"
#include "base/scoped_observation.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"  // Growser-gh61
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/test/bind.h"
#include "base/test/run_until.h"
#include "base/files/file_util.h"
#include "base/test/scoped_feature_list.h"
#include "base/test/test_future.h"  // Growser-gh15, Growser-gh58
#include "base/test/test_timeouts.h"
#include "base/threading/thread_restrictions.h"  // Growser-gh60
#include "brave/app/brave_command_ids.h"
#include "brave/browser/sessions/brave_session_keys.h"  // Growser-gh61
#include "brave/browser/ui/browser_commands.h"
#include "brave/browser/ui/focus_mode/focus_mode_controller.h"
#include "brave/browser/ui/focus_mode/focus_mode_features.h"
#include "brave/browser/ui/sidebar/sidebar_browsertest_base.h"
#include "brave/browser/ui/sidebar/sidebar_controller.h"
#include "brave/browser/ui/sidebar/sidebar_model.h"
#include "brave/browser/ui/sidebar/sidebar_pinned_tab_data.h"  // Growser-gh61
#include "brave/browser/ui/sidebar/sidebar_service_factory.h"
#include "brave/browser/ui/sidebar/sidebar_utils.h"
#include "brave/browser/ui/sidebar/sidebar_web_panel_controller.h"
#include "brave/browser/ui/tabs/brave_tab_prefs.h"
#include "brave/browser/ui/tabs/public/shared_pinned_tab_utils.h"  // Growser-gh77
#include "brave/browser/ui/tabs/public/vertical_tab_controller.h"
#include "brave/browser/ui/views/brave_layout_provider.h"
#include "brave/browser/ui/views/frame/brave_browser_view.h"
#include "brave/browser/ui/views/frame/brave_contents_view_util.h"
#include "brave/browser/ui/views/frame/split_view/brave_contents_container_view.h"
#include "brave/browser/ui/views/frame/split_view/brave_multi_contents_view.h"
#include "brave/browser/ui/views/frame/split_view/brave_multi_contents_view_mini_toolbar.h"
#include "brave/browser/ui/views/frame/vertical_tabs/vertical_tab_strip_container_view.h"
#include "brave/browser/ui/views/frame/vertical_tabs/vertical_tab_strip_region_view.h"
#include "brave/browser/ui/views/side_panel/brave_side_panel_header.h"
#include "brave/browser/ui/views/side_panel/brave_side_panel_resize_area.h"
#include "brave/browser/ui/views/side_panel/side_panel_utils.h"
#include "brave/browser/ui/views/sidebar/sidebar_container_view.h"
#include "brave/browser/ui/views/sidebar/sidebar_control_view.h"
// Growser-gh61
#include "brave/browser/ui/views/sidebar/sidebar_edit_pin_bubble.h"
#include "brave/browser/ui/views/sidebar/sidebar_item_view.h"
#include "brave/browser/ui/views/sidebar/sidebar_items_contents_view.h"
#include "brave/browser/ui/views/sidebar/sidebar_items_scroll_view.h"
#include "brave/browser/ui/views/sidebar/sidebar_pinned_tabs_view.h"
#include "brave/browser/ui/views/sidebar/sidebar_pinned_tab_view.h"
#include "brave/components/containers/core/browser/containers_settings_handler.h"  // Growser-gh15
#include "brave/components/containers/core/browser/containers_test_utils.h"
#include "brave/components/containers/core/common/features.h"
#include "brave/components/containers/core/mojom/containers.mojom.h"
#include "brave/browser/ui/views/toolbar/brave_toolbar_view.h"
#include "brave/browser/ui/views/toolbar/side_panel_button.h"
#include "brave/common/pref_names.h"
#include "brave/components/ai_chat/core/common/buildflags/buildflags.h"
#include "brave/components/brave_talk/buildflags/buildflags.h"
#include "brave/components/brave_wallet/common/buildflags/buildflags.h"
#include "brave/components/constants/pref_names.h"  // Growser-gh61
#include "brave/components/constants/brave_switches.h"
#include "brave/components/playlist/core/common/buildflags/buildflags.h"
#include "brave/components/sidebar/browser/constants.h"
#include "brave/components/sidebar/browser/pref_names.h"
#include "brave/components/sidebar/browser/sidebar_item.h"
#include "brave/components/sidebar/browser/sidebar_service.h"
#include "brave/components/sidebar/common/features.h"
// Growser-gh61
#include "brave/components/static_redirect_helper/static_redirect_helper.h"
#include "brave/components/tor/buildflags/buildflags.h"
#include "brave/grit/brave_generated_resources.h"  // Growser-gh77
#include "build/build_config.h"
#include "chrome/app/chrome_command_ids.h"     // Growser-gh61
#include "chrome/browser/browser_process.h"  // Growser-gh58
// Growser-gh61
#include "chrome/browser/image_fetcher/image_fetcher_service_factory.h"
#include "chrome/browser/prefs/session_startup_pref.h"  // Growser-gh61
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_key.h"        // Growser-gh61
#include "chrome/browser/profiles/profile_manager.h"    // Growser-gh58
#include "chrome/browser/profiles/profile_test_util.h"  // Growser-gh58
#include "chrome/browser/profiles/profile_window.h"     // Growser-gh58
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/sessions/session_service.h"          // Growser-gh61
#include "chrome/browser/sessions/session_service_factory.h"  // Growser-gh61
#include "chrome/browser/ui/browser_command_controller.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"  // Growser-gh15
#include "chrome/browser/ui/browser_element_identifiers.h"  // Growser-gh92
#include "chrome/browser/ui/browser_tabstrip.h"
#include "brave/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/side_panel/side_panel_entry.h"
#include "chrome/browser/ui/side_panel/side_panel_registry.h"
#include "chrome/browser/ui/side_panel/side_panel_ui.h"
#include "chrome/browser/ui/tabs/features.h"
#include "chrome/browser/ui/tabs/pinned_tab_codec.h"  // Growser-gh61
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/favicon/content/content_favicon_driver.h"
#include "components/image_fetcher/core/image_fetcher_service.h"  // Growser-gh61
#include "components/image_fetcher/core/mock_image_fetcher.h"     // Growser-gh61
#include "components/image_fetcher/core/request_metadata.h"       // Growser-gh61
#include "chrome/browser/ui/tabs/tab_data.h"  // Growser-232
#include "components/tabs/public/tab_interface.h"
#include "components/sessions/content/session_tab_helper.h"  // Growser-gh61
#include "chrome/browser/ui/ui_features.h"
#include "chrome/common/chrome_switches.h"  // Growser-gh61
#include "chrome/browser/ui/views/chrome_layout_provider.h"
#include "chrome/browser/ui/views/frame/multi_contents_view.h"
#include "chrome/browser/ui/views/frame/toolbar_button_provider.h"
#include "chrome/browser/ui/views/side_panel/side_panel.h"
// Growser-gh15
#include "chrome/browser/ui/views/frame/toolbar_button_provider.h"
#include "chrome/browser/ui/views/tabs/tab.h"
#include "chrome/browser/ui/views/tabs/tab_strip.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"  // Growser-gh92
#include "chrome/common/chrome_switches.h"
#include "chrome/common/pref_names.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/search_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/blocked_content/popup_blocker_tab_helper.h"  // Growser-gh104
#include "components/prefs/pref_service.h"
#include "content/public/browser/javascript_dialog_manager.h"  // Growser-gh88
#include "content/public/browser/navigation_controller.h"  // Growser-gh61
#include "content/public/browser/navigation_entry.h"  // Growser-gh61
#include "content/public/browser/page_navigator.h"  // Growser-gh104
#include "content/public/browser/render_frame_host.h"   // Growser-gh15
#include "content/public/browser/web_contents.h"           // Growser-gh61
#include "content/public/browser/web_contents_delegate.h"  // Growser-gh92
#include "content/public/common/content_features.h"  // Growser-gh92
#include "content/public/common/referrer.h"  // Growser-gh104
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"  // Growser-gh61
#include "content/public/test/test_navigation_observer.h"  // Growser-gh61
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "net/test/embedded_test_server/http_request.h"
#include "skia/ext/image_operations.h"
#include "testing/gmock/include/gmock/gmock-matchers.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "third_party/abseil-cpp/absl/strings/str_format.h"
#include "ui/base/l10n/l10n_util.h"  // Growser-gh77
#include "ui/base/models/combobox_model.h"  // Growser-gh15
#include "ui/base/mojom/menu_source_type.mojom-shared.h"  // Growser-gh61
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "ui/base/page_transition_types.h"  // Growser-gh104
#include "ui/base/ui_base_features.h"
#include "ui/compositor/layer.h"
#include "ui/display/screen.h"
#include "ui/display/test/test_screen.h"
#include "ui/events/base_event_utils.h"
#include "ui/events/event.h"
#include "ui/events/test/event_generator.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/animation_test_api.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/image/image_skia_operations.h"
#include "ui/gfx/image/image_skia_rep.h"
#include "ui/gfx/image/image_unittest_util.h"
#include "ui/shell_dialogs/fake_select_file_dialog.h"  // Growser-gh60
#include "ui/views/animation/ink_drop.h"
#include "ui/views/controls/resize_area.h"
#include "ui/views/controls/scroll_view.h"  // Growser-gh77
#include "ui/views/controls/button/button_controller.h"  // Growser-gh61
#include "ui/views/controls/button/image_button.h"  // Growser-gh60
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/textfield/textfield.h"  // Growser-gh61
#include "ui/views/layout/layout_provider.h"
#include "ui/views/view.h"
#include "ui/views/controls/combobox/combobox.h"  // Growser-gh15
#include "ui/views/controls/image_view.h"  // Growser-gh15
#include "ui/views/controls/label.h"  // Growser-gh15
#include "ui/views/controls/menu/menu_controller.h"  // Growser-gh92
#include "ui/views/controls/menu/menu_item_view.h"  // Growser-gh92
#include "ui/views/controls/menu/submenu_view.h"  // Growser-gh92
#include "ui/views/test/views_test_utils.h"
#include "ui/views/background.h"  // Growser-gh15
#include "ui/views/bubble/bubble_anchor.h"  // Growser-gh15
#include "ui/views/view_utils.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/views/paint_info.h"
#include "ui/compositor/canvas_painter.h"
#include "ui/gfx/canvas.h"  // Growser-gh15
#include "ui/views/widget/any_widget_observer.h"  // Growser-gh61
#include "ui/views/widget/widget_utils.h"
#include "ui/views/window/dialog_delegate.h"  // Growser-gh61
#include "url/url_constants.h"

#if BUILDFLAG(ENABLE_AI_CHAT)
#include "brave/components/ai_chat/core/common/features.h"
#endif

#if BUILDFLAG(ENABLE_PLAYLIST)
#include "brave/components/playlist/core/common/features.h"
#endif

#if BUILDFLAG(ENABLE_BRAVE_WALLET)
#include "brave/components/brave_wallet/common/features.h"
#include "brave/components/brave_wallet/common/web_ui_constants.h"
#endif

#if BUILDFLAG(ENABLE_TOR)
#include "brave/browser/tor/tor_profile_manager.h"
#endif

using ::testing::Eq;
using ::testing::Ne;
using ::testing::Optional;

namespace sidebar {

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, BasicTest) {
  EXPECT_TRUE(!!GetSidePanelToolbarButton()->context_menu_controller());

  // Initially, active index is not set.
  EXPECT_THAT(model()->active_index(), Eq(std::nullopt));

  // Check sidebar UI is initalized properly.
  EXPECT_TRUE(!!controller()->sidebar());

  // `active_index()` is updated synchronously when the panel is shown/closed,
  // but `IsSidePanelShowing()` only flips once the entry finishes loading
  // asynchronously. Toggling again before the panel is actually showing makes
  // SidePanelCoordinator::Toggle() re-show instead of close, so wait on both.
  auto* panel_ui = SidePanelUI::From(browser());
  chrome::BrowserCommandController::From(browser())->ExecuteCommand(
      IDC_TOGGLE_SIDEBAR);
  WaitUntil(base::BindLambdaForTesting([&]() {
    return !!model()->active_index() && panel_ui->IsSidePanelShowing();
  }));
  // Check active index is non-null.
  EXPECT_THAT(model()->active_index(), Ne(std::nullopt));

  chrome::BrowserCommandController::From(browser())->ExecuteCommand(
      IDC_TOGGLE_SIDEBAR);
  WaitUntil(base::BindLambdaForTesting([&]() {
    return !model()->active_index() && !panel_ui->IsSidePanelShowing();
  }));
  // Check active index is null.
  EXPECT_THAT(model()->active_index(), Eq(std::nullopt));

  auto expected_count = GetDefaultItemCount();
  EXPECT_EQ(expected_count, model()->GetAllSidebarItems().size());

  // Activate item that opens in panel.
  const size_t first_panel_item_index = GetFirstPanelItemIndex();
  const auto& first_panel_item =
      controller()->model()->GetAllSidebarItems()[first_panel_item_index];

  controller()->OnItemPressed(first_panel_item_index);
  WaitUntil(
      base::BindLambdaForTesting([&]() { return !!model()->active_index(); }));
  EXPECT_THAT(model()->active_index(), Optional(first_panel_item_index));
  EXPECT_TRUE(controller()->IsActiveIndex(first_panel_item_index));

  // Get first index of item that opens in a new tab (not panel).
  // Note: Web-type items (e.g., kBraveTalk) may not exist if their
  // respective features are disabled.
  const size_t first_web_item_index = GetFirstWebItemIndex();
  int active_item_index = first_panel_item_index;
  if (first_web_item_index < model()->GetAllSidebarItems().size()) {
    const auto item = model()->GetAllSidebarItems()[first_web_item_index];
    EXPECT_FALSE(item.opens_in_panel());
    controller()->OnItemPressed(first_web_item_index);
  }
  EXPECT_THAT(model()->active_index(), Optional(active_item_index));

  SidePanelUI::From(browser())->Close();
  WaitUntil(
      base::BindLambdaForTesting([&]() { return !model()->active_index(); }));
  EXPECT_THAT(model()->active_index(), Eq(std::nullopt));

  SidePanelUI::From(browser())->Show(sidebar::SidePanelIdFromSideBarItemType(
      first_panel_item.built_in_item_type));
  WaitUntil(
      base::BindLambdaForTesting([&]() { return !!model()->active_index(); }));
  EXPECT_THAT(model()->active_index(), Optional(active_item_index));

  auto* sidebar_service =
      SidebarServiceFactory::GetForProfile(browser()->GetProfile());

  // Move active item to the next index to make sure it's not the first item.
  sidebar_service->MoveItem(first_panel_item_index, first_panel_item_index + 1);
  active_item_index++;
  EXPECT_THAT(model()->active_index(), Eq(active_item_index));

  // Remove Item at index 0 to change active index.
  sidebar_service->RemoveItemAt(0);
  active_item_index--;
  --expected_count;

  // Wait for sidebar item removal to complete before navigation.
  WaitUntil(base::BindLambdaForTesting([&]() {
    return model()->GetAllSidebarItems().size() == expected_count;
  }));
  EXPECT_EQ(expected_count, model()->GetAllSidebarItems().size());
  EXPECT_THAT(model()->active_index(), Optional(active_item_index));

  // Navigate to a non-NTP page first to ensure we can add it to sidebar
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://settings/")));

  // If current active tab is not NTP, we can add current url to sidebar.
  EXPECT_TRUE(CanAddCurrentActiveTabToSidebar(browser()));

  // If current active tab is NTP, we can't add current url to sidebar.
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("chrome://newtab/")));
  EXPECT_FALSE(CanAddCurrentActiveTabToSidebar(browser()));

  // Check |BrowserView::find_bar_host_view_| is the last child view.
  // If not, findbar dialog is not positioned properly.
  BrowserView* browser_view = BrowserView::GetBrowserViewForBrowser(browser());
  auto find_bar_host_view_index =
      browser_view->GetIndexOf(browser_view->find_bar_host_view());
  EXPECT_THAT(find_bar_host_view_index,
              Optional(browser_view->children().size() - 1));
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, WebTypePanelTest) {
  auto expected_count = GetDefaultItemCount();
  EXPECT_EQ(expected_count, model()->GetAllSidebarItems().size());

  // Add an item
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("chrome://settings/")));
  int current_tab_index = tab_model()->active_index();
  EXPECT_EQ(0, current_tab_index);
  EXPECT_TRUE(CanAddCurrentActiveTabToSidebar(browser()));
  controller()->AddItemWithCurrentTab();
  // Verify new size
  EXPECT_EQ(++expected_count, model()->GetAllSidebarItems().size());

  // Load NTP in a new tab and activate it. (tab index 1)
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("chrome://newtab/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  current_tab_index = tab_model()->active_index();
  EXPECT_EQ(1, current_tab_index);

  // Activate sidebar item(chrome://settings) and check existing first tab is
  // activated.
  auto items = model()->GetAllSidebarItems();
  auto iter =
      std::ranges::find(items, GURL("chrome://settings/"), &SidebarItem::url);
  EXPECT_NE(items.end(), iter);
  controller()->OnItemPressed(std::distance(items.begin(), iter));
  EXPECT_EQ(0, tab_model()->active_index());
  EXPECT_EQ(tab_model()->GetWebContentsAt(0)->GetVisibleURL(), iter->url);

#if BUILDFLAG(ENABLE_BRAVE_WALLET)
  // Activate second sidebar item(wallet) and check it's loaded at current tab.
  iter = std::ranges::find(items, SidebarItem::BuiltInItemType::kWallet,
                           &SidebarItem::built_in_item_type);
  EXPECT_NE(items.end(), iter);
  controller()->OnItemPressed(std::distance(items.begin(), iter));
  EXPECT_EQ(0, tab_model()->active_index());
  EXPECT_EQ(tab_model()->GetWebContentsAt(0)->GetVisibleURL(), iter->url);
#endif

  // New tab is not created.
  EXPECT_EQ(2, tab_model()->count());
}

#if BUILDFLAG(ENABLE_BRAVE_WALLET)
// Wallet sidebar tests with kBraveWalletSidePanel enabled: wallet item
// opens as a side panel instead of navigating a tab.
class SidebarBrowserTestWalletSidePanel : public SidebarBrowserTest {
 public:
  SidebarBrowserTestWalletSidePanel() {
    wallet_feature_.InitAndEnableFeature(
        brave_wallet::features::kBraveWalletSidePanel);
  }

 protected:
  // Activates the wallet side panel via SidePanelUI (not OnItemPressed, which
  // also toggles the panel). Returns the item index.
  std::optional<size_t> ActivateWalletPanel() {
    auto index = model()->GetIndexOf(SidebarItem::BuiltInItemType::kWallet);
    EXPECT_TRUE(index.has_value());

    auto* panel_ui = SidePanelUI::From(browser());
    EXPECT_TRUE(panel_ui);
    panel_ui->Show(SidePanelEntryId::kWallet);

    EXPECT_TRUE(base::test::RunUntil([&]() {
      return panel_ui &&
             panel_ui->GetCurrentEntryId() == SidePanelEntryId::kWallet;
    }));
    return index;
  }

 private:
  base::test::ScopedFeatureList wallet_feature_;
};

IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWalletSidePanel, WalletSidePanel) {
  const auto items = model()->GetAllSidebarItems();
  const auto wallet_item_iter =
      std::ranges::find(items, SidebarItem::BuiltInItemType::kWallet,
                        &SidebarItem::built_in_item_type);
  ASSERT_NE(wallet_item_iter, items.cend());
  EXPECT_TRUE(wallet_item_iter->is_side_panel_type());

  const int initial_tab_count = tab_model()->count();

  ActivateWalletPanel();

  auto* panel_ui = SidePanelUI::From(browser());
  ASSERT_TRUE(panel_ui);
  auto current_entry = panel_ui->GetCurrentEntryId();
  ASSERT_TRUE(current_entry.has_value());
  EXPECT_EQ(SidePanelEntryId::kWallet, *current_entry);

  // Opening wallet as a side panel should not create a new tab.
  EXPECT_EQ(initial_tab_count, tab_model()->count());
}

// Wallet is contextual (per-tab): opening it on one tab should not keep it
// active after switching to another tab that has not opened it.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWalletSidePanel,
                       WalletSidePanelIsTabSpecific) {
  auto wallet_item_index = ActivateWalletPanel();
  ASSERT_TRUE(wallet_item_index.has_value());

  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("chrome://newtab/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ASSERT_EQ(2, tab_model()->count());

  // New tab should not show the wallet panel as active.
  EXPECT_NE(model()->active_index(), wallet_item_index);

  // Returning to the original tab restores the contextual wallet panel.
  tab_model()->ActivateTabAt(0);
  EXPECT_EQ(model()->active_index(), wallet_item_index);
  auto* panel_ui = SidePanelUI::From(browser());
  ASSERT_TRUE(panel_ui);
  EXPECT_EQ(SidePanelEntryId::kWallet, panel_ui->GetCurrentEntryId());
}

// Built-in Wallet keeps its page URL even when it opens a side panel, so the
// + bubble does not offer the current brave://wallet tab as a web shortcut.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWalletSidePanel,
                       CannotAddWalletPageWhenBuiltInItemExists) {
  const auto items = model()->GetAllSidebarItems();
  const auto wallet_item_iter =
      std::ranges::find(items, SidebarItem::BuiltInItemType::kWallet,
                        &SidebarItem::built_in_item_type);
  ASSERT_NE(wallet_item_iter, items.cend());
  EXPECT_EQ(GURL(kBraveUIWalletPageURL), wallet_item_iter->url);
  EXPECT_TRUE(wallet_item_iter->is_side_panel_type());

  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("brave://wallet/")));
  EXPECT_FALSE(CanAddCurrentActiveTabToSidebar(browser()));
}
#endif  // BUILDFLAG(ENABLE_BRAVE_WALLET)

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, PRE_LastlyUsedSidePanelItemTest) {
  auto* panel_ui = SidePanelUI::From(browser());
  panel_ui->Show(SidePanelEntryId::kBookmarks);

  // Wait till panel UI opens.
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return GetSidePanel()->GetVisible(); }));

  // Check bookmarks panel is shown.
  auto bookmark_item_index =
      model()->GetIndexOf(SidebarItem::BuiltInItemType::kBookmarks);
  ASSERT_TRUE(bookmark_item_index.has_value());
  EXPECT_TRUE(controller()->IsActiveIndex(bookmark_item_index));
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, LastlyUsedSidePanelItemTest) {
  auto* panel_ui = SidePanelUI::From(browser());
  panel_ui->Toggle();

  // Wait till panel UI opens.
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return GetSidePanel()->GetVisible(); }));

  // Check bookmarks item is opened after toggle.
  auto bookmark_item_index =
      model()->GetIndexOf(SidebarItem::BuiltInItemType::kBookmarks);
  ASSERT_TRUE(bookmark_item_index.has_value());
  EXPECT_TRUE(controller()->IsActiveIndex(bookmark_item_index));
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, DefaultEntryTest) {
  auto* panel_ui = SidePanelUI::From(browser());
  auto bookmark_item_index =
      model()->GetIndexOf(SidebarItem::BuiltInItemType::kBookmarks);
  panel_ui->Show(SidePanelEntryId::kBookmarks);

  // Wait till bookmark panel is activated.
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return controller()->IsActiveIndex(bookmark_item_index); }));

  panel_ui->Close();
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return !panel_ui->GetCurrentEntryId().has_value(); }));

  // Remove bookmarks and check it's gone.
  SidebarServiceFactory::GetForProfile(browser()->GetProfile())
      ->RemoveItemAt(*bookmark_item_index);
  EXPECT_FALSE(!!model()->GetIndexOf(SidebarItem::BuiltInItemType::kBookmarks));

  // Open panel w/o entry id.
  panel_ui->Toggle();
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return panel_ui->GetCurrentEntryId().has_value(); }));
  // Check bookmark panel is not opened again as it's deleted item.
  EXPECT_NE(SidePanelEntryId::kBookmarks, panel_ui->GetCurrentEntryId());
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, ItemDragIndicatorCalcTest) {
  auto sidebar_items_contents_view = GetSidebarItemsContentsView(controller());
  gfx::Rect contents_view_rect = sidebar_items_contents_view->GetLocalBounds();
  views::View::ConvertRectToScreen(sidebar_items_contents_view,
                                   &contents_view_rect);
  gfx::Point screen_position = contents_view_rect.origin();
  screen_position.Offset(5, 0);

  // Any point from items contents view should have proper drag indicator index.
  for (int i = 0; i < contents_view_rect.height(); ++i) {
    gfx::Point simulated_mouse_drag_point = screen_position;
    simulated_mouse_drag_point.Offset(0, i);
    VerifyTargetDragIndicatorIndexCalc(simulated_mouse_drag_point);
  }
}

class SidebarBrowserWithSplitViewTest
    : public SidebarBrowserTest,
      public testing::WithParamInterface<bool> {
 public:
  SidebarBrowserWithSplitViewTest() = default;
  ~SidebarBrowserWithSplitViewTest() override = default;

  void SetUpOnMainThread() override {
    SidebarBrowserTest::SetUpOnMainThread();
    browser()->GetProfile()->GetPrefs()->SetBoolean(kWebViewRoundedCorners,
                                                    GetParam());
  }

  void NewSplitTab() {
    chrome::NewSplitTab(browser(), split_tabs::SplitTabLayout::kSideBySide,
                        split_tabs::SplitTabCreatedSource::kTabContextMenu);
  }

  // Use this when left split view is active.
  views::View* GetStartSplitContentsView() {
    return browser_view()
        ->GetBraveMultiContentsView()
        ->GetActiveContentsContainerView();
  }

  // Use this when left split view is active.
  views::View* GetEndSplitContentsView() {
    return browser_view()
        ->GetBraveMultiContentsView()
        ->GetInactiveContentsContainerView();
  }

  BraveBrowserView* browser_view() {
    return BraveBrowserView::From(
        BrowserView::GetBrowserViewForBrowser(browser()));
  }

 private:
  display::test::TestScreen screen{/*create_display=*/true,
                                   /*register_screen=*/true};
};

IN_PROC_BROWSER_TEST_P(SidebarBrowserWithSplitViewTest,
                       ShowSidebarOnMouseOverTest) {  // Growser-gh88
  auto scoped_mode = gfx::AnimationTestApi::SetRichAnimationRenderMode(
      gfx::Animation::RichAnimationRenderMode::FORCE_DISABLED);

  auto* service = SidebarServiceFactory::GetForProfile(browser()->GetProfile());
  service->SetSidebarShowOption(
      SidebarService::ShowSidebarOption::kShowOnMouseOver);

  // To put sidebar right position after changing show option.
  browser_view()->DeprecatedLayoutImmediately();

  auto* browser_view = BraveBrowserView::GetBrowserViewForBrowser(browser());

  auto* prefs = browser()->GetProfile()->GetPrefs();
  auto* sidebar_container = GetSidebarContainerView();
  auto* screen = display::Screen::Get();

  auto contents_area_view_rect =
      browser_view->GetBoundingBoxInScreenForMouseOverHandling();
  EXPECT_EQ(browser_view->width(), contents_area_view_rect.width());

  // Check sidebar is not shown.
  EXPECT_FALSE(sidebar_container->IsSidebarVisible());

  // Growser-184: this half is about the sidebar on the RIGHT, and it has to say
  // so rather than inherit a default. Upstream leaned on Chromium's
  // (kSidePanelHorizontalAlignment true = right); ours is false since
  // growser#78 - the sidebar opens on the left - so the right-hand hot corner
  // was never where this looked, and only this first probe failed, which reads
  // like a macOS quirk and is nothing of the sort. The assertion below is the
  // pin: if our default ever moves back, this says so, instead of a hot corner
  // going quiet.
  EXPECT_FALSE(prefs->GetBoolean(prefs::kSidePanelHorizontalAlignment))
      << "growser#78: the sidebar opens on the left by default";
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, true);

  // Set mouse position inside the mouse hover area to check sidebar UI is shown
  // with that mouse position when sidebar is on right side.
  gfx::Point mouse_position = contents_area_view_rect.top_right();
  mouse_position.Offset(-2, 2);
  screen->SetCursorScreenPointForTesting(mouse_position);
  HandleBrowserWindowMouseEvent();
  EXPECT_TRUE(sidebar_container->IsSidebarVisible());

  // Check when sidebar on left.
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, false);

  // Hide sidebar.
  HideSidebar();
  EXPECT_FALSE(sidebar_container->IsSidebarVisible());

  // Set mouse position inside the mouse hover area to check sidebar UI is shown
  // with that mouse position when sidebar is on left side.
  mouse_position = contents_area_view_rect.origin();
  mouse_position.Offset(2, 2);
  screen->SetCursorScreenPointForTesting(mouse_position);
  HandleBrowserWindowMouseEvent();
  EXPECT_TRUE(sidebar_container->IsSidebarVisible());

  // Hide sidebar.
  HideSidebar();
  EXPECT_FALSE(sidebar_container->IsSidebarVisible());

  // Check with the space between window border and contents.
  // We have that space with rounded corners.
  // When mouse moves into that space, sidebar should be visible.
  mouse_position = contents_area_view_rect.origin();
  screen->SetCursorScreenPointForTesting(mouse_position);
  HandleBrowserWindowMouseEvent();
  EXPECT_TRUE(sidebar_container->IsSidebarVisible());

  // Hide sidebar.
  HideSidebar();
  EXPECT_FALSE(sidebar_container->IsSidebarVisible());

  // Test with split view.
  // With sidebar on left, only left split view contents' left side hot
  // corner should trigger split view.
  NewSplitTab();
  auto* tab_strip_model = browser()->tab_strip_model();
  EXPECT_EQ(2, tab_strip_model->count());

  // Make left split view as active to make secondary container put
  // at right side(end).
  tab_strip_model->ActivateTabAt(0);

  // Split containers are positioned by a scheduled layout. Flush it before
  // reading their bounds, otherwise the end container still has its initial
  // empty bounds at the contents area's origin.
  RunScheduledLayouts();

  auto* left_split_view = GetStartSplitContentsView();
  auto* right_split_view = GetEndSplitContentsView();
  ASSERT_FALSE(right_split_view->bounds().IsEmpty());

  // Check left split view's left hot corner handles.
  mouse_position = left_split_view->GetLocalBounds().origin();
  mouse_position.Offset(2, 2);
  views::View::ConvertPointToScreen(left_split_view, &mouse_position);
  screen->SetCursorScreenPointForTesting(mouse_position);
  HandleBrowserWindowMouseEvent();
  EXPECT_TRUE(sidebar_container->IsSidebarVisible());

  // Hide sidebar.
  HideSidebar();
  EXPECT_FALSE(sidebar_container->IsSidebarVisible());

  // Check right split view's left hot corner doesn't handle.
  mouse_position = right_split_view->GetLocalBounds().origin();
  mouse_position.Offset(2, 2);
  views::View::ConvertPointToScreen(right_split_view, &mouse_position);
  screen->SetCursorScreenPointForTesting(mouse_position);
  HandleBrowserWindowMouseEvent();
  EXPECT_FALSE(sidebar_container->IsSidebarVisible());
}

INSTANTIATE_TEST_SUITE_P(
    /* no prefix */,
    SidebarBrowserWithSplitViewTest,
    ::testing::Bool());

// The vertical tab strip is laid out outside the sidebar, so when both are on
// the same side the sidebar's hot corner has to start where the strip ends.
class SidebarBrowserTestWithVerticalTabs : public SidebarBrowserTest {
 public:
  SidebarBrowserTestWithVerticalTabs() {
    // The "hide completely when collapsed" pref is only registered behind this
    // flag.
    feature_list_.InitAndEnableFeature(tabs::kBraveVerticalTabHideCompletely);
  }
  ~SidebarBrowserTestWithVerticalTabs() override = default;

  void SetUpOnMainThread() override {
    SidebarBrowserTest::SetUpOnMainThread();

    SidebarServiceFactory::GetForProfile(browser()->GetProfile())
        ->SetSidebarShowOption(
            SidebarService::ShowSidebarOption::kShowOnMouseOver);
    brave::ToggleVerticalTabStrip(browser());
    ASSERT_TRUE(
        VerticalTabController::From(browser())->ShouldShowBraveVerticalTabs());
    RunScheduledLayouts();
  }

  PrefService* GetPrefs() { return browser()->GetProfile()->GetPrefs(); }

  void SetSidebarOnRight(bool on_right) {
    GetPrefs()->SetBoolean(prefs::kSidePanelHorizontalAlignment, on_right);
    RunScheduledLayouts();
    ASSERT_EQ(on_right, !IsSidebarUIOnLeft());
  }

  void SetVerticalTabOnRight(bool on_right) {
    GetPrefs()->SetBoolean(brave_tabs::kVerticalTabsOnRight, on_right);
    RunScheduledLayouts();
  }

  // Width the vertical tab strip renders at the window edge. With rounded
  // contents this is wider than the width the layout insets the contents by.
  int GetVerticalTabStripWidth() {
    return browser_view()->vertical_tab_strip_container_view()->width();
  }

  BraveVerticalTabStripRegionView* GetVerticalTabStripRegionView() {
    return browser_view()
        ->vertical_tab_strip_container_view()
        ->vertical_tab_strip_region_view();
  }

  // Point |offset_from_edge| inward from the sidebar's window edge.
  gfx::Point PointAtOffsetFromEdge(int offset_from_edge) {
    const bool on_left = IsSidebarUIOnLeft();
    const auto detect_bounds =
        browser_view()->GetBoundingBoxInScreenForMouseOverHandling();
    gfx::Point position =
        on_left ? detect_bounds.origin() : detect_bounds.top_right();
    position.Offset(on_left ? offset_from_edge : -offset_from_edge, 2);
    return position;
  }

  // Hides the sidebar, then moves the cursor |offset_from_edge| inward from the
  // sidebar's window edge and dispatches a mouse move.
  bool RevealsSidebarAtOffsetFromEdge(int offset_from_edge) {
    HideSidebar();
    EXPECT_FALSE(GetSidebarContainerView()->IsSidebarVisible());

    display::Screen::Get()->SetCursorScreenPointForTesting(
        PointAtOffsetFromEdge(offset_from_edge));
    HandleBrowserWindowMouseEvent();
    return GetSidebarContainerView()->IsSidebarVisible();
  }

  // Moves the cursor to the middle of the window and dispatches a mouse move,
  // which collapses the strip if it was floating.
  void CollapseVerticalTabStrip() {
    display::Screen::Get()->SetCursorScreenPointForTesting(
        browser_view()->GetBoundsInScreen().CenterPoint());
    HandleBrowserWindowMouseEvent();
    RunScheduledLayouts();
    ASSERT_EQ(BraveVerticalTabStripRegionView::State::kCollapsed,
              GetVerticalTabStripRegionView()->state());
  }

 private:
  base::test::ScopedFeatureList feature_list_;

  // The hot corner is checked against Screen::GetCursorScreenPoint() rather
  // than the event location, and only TestScreen implements
  // SetCursorScreenPointForTesting().
  display::test::TestScreen screen_{/*create_display=*/true,
                                    /*register_screen=*/true};
};

IN_PROC_BROWSER_TEST_F(
    SidebarBrowserTestWithVerticalTabs,
    HotCornerExcludesVerticalTabStripOnSameSideTest) {  // Growser-gh88
  // Rounded contents move the strip's inner edge past the width the layout
  // insets the contents by, so the hot corner has to follow the rendered edge.
  for (const bool rounded_corners : {false, true}) {
    SCOPED_TRACE(rounded_corners ? "rounded corners" : "square corners");
    GetPrefs()->SetBoolean(kWebViewRoundedCorners, rounded_corners);
    RunScheduledLayouts();

    for (const bool on_right : {false, true}) {
      SCOPED_TRACE(on_right ? "both on right" : "both on left");
      SetVerticalTabOnRight(on_right);
      SetSidebarOnRight(on_right);

      const int vertical_tab_width = GetVerticalTabStripWidth();
      ASSERT_GT(vertical_tab_width, 0);

      // The window edge belongs to the vertical tab strip.
      EXPECT_FALSE(RevealsSidebarAtOffsetFromEdge(2));

      // Just inside the strip's inner edge is the sidebar's hot corner.
      EXPECT_TRUE(RevealsSidebarAtOffsetFromEdge(vertical_tab_width + 2));
    }
  }
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWithVerticalTabs,
                       HotCornerKeepsWindowEdgeOnOppositeSideTest) {  // Growser-gh88
  SetVerticalTabOnRight(false);
  SetSidebarOnRight(true);

  ASSERT_GT(GetVerticalTabStripWidth(), 0);

  // Nothing sits outside the sidebar, so the window edge still reveals it.
  EXPECT_TRUE(RevealsSidebarAtOffsetFromEdge(2));
}

// When the strip is collapsed to zero width it floats over the contents and
// keeps the window edge for its own hover handling.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWithVerticalTabs,
                       HotCornerYieldsToFloatingVerticalTabStripTest) {
  SetVerticalTabOnRight(false);
  SetSidebarOnRight(false);

  GetPrefs()->SetBoolean(brave_tabs::kVerticalTabsHideCompletelyWhenCollapsed,
                         true);
  GetPrefs()->SetBoolean(brave_tabs::kVerticalTabsCollapsed, true);
  RunScheduledLayouts();
  ASSERT_EQ(0, GetVerticalTabStripWidth());

  EXPECT_FALSE(RevealsSidebarAtOffsetFromEdge(2));
}

// While floating, the strip draws over the contents without taking any extra
// width from them, so it covers where the sidebar's hot corner sits at rest.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWithVerticalTabs,
                       HotCornerYieldsToFloatedOpenVerticalTabStripTest) {
  GetPrefs()->SetBoolean(brave_tabs::kVerticalTabsFloatingEnabled, true);
  GetPrefs()->SetBoolean(brave_tabs::kVerticalTabsHideCompletelyWhenCollapsed,
                         false);
  GetPrefs()->SetBoolean(brave_tabs::kVerticalTabsCollapsed, true);

  for (const bool on_right : {false, true}) {
    SCOPED_TRACE(on_right ? "both on right" : "both on left");
    SetVerticalTabOnRight(on_right);
    SetSidebarOnRight(on_right);
    CollapseVerticalTabStrip();

    const int collapsed_width = GetVerticalTabStripWidth();
    ASSERT_GT(collapsed_width, 0);

    // The window edge belongs to the collapsed strip, and hovering it floats
    // the strip open over the contents.
    EXPECT_FALSE(RevealsSidebarAtOffsetFromEdge(2));
    RunScheduledLayouts();
    ASSERT_EQ(BraveVerticalTabStripRegionView::State::kFloating,
              GetVerticalTabStripRegionView()->state());
    ASSERT_GT(GetVerticalTabStripWidth(), collapsed_width);

    // The hot corner the collapsed strip left behind is now under the floated
    // open strip.
    EXPECT_FALSE(RevealsSidebarAtOffsetFromEdge(collapsed_width + 2));
  }
}

class SidebarBrowserWithWebPanelTest
    : public SidebarBrowserTest,
      public testing::WithParamInterface<bool> {
 public:
  SidebarBrowserWithWebPanelTest() {
    if (GetParam()) {
      scoped_features_.InitAndEnableFeature(
          sidebar::features::kSidebarWebPanel);
    }
  }
  ~SidebarBrowserWithWebPanelTest() override = default;

  BraveMultiContentsView* GetBraveMultiContentsView() {
    return browser_view()->GetBraveMultiContentsView();
  }

  bool IsWebPanelEnabled() const {
    return base::FeatureList::IsEnabled(features::kSidebarWebPanel);
  }

  SidebarWebPanelController* web_panel_controller() {
    return controller()->GetWebPanelController();
  }

 private:
  base::test::ScopedFeatureList scoped_features_;
};

IN_PROC_BROWSER_TEST_P(SidebarBrowserWithWebPanelTest, WebPanelTest) {
  // The container is created on first use, so it doesn't exist yet regardless
  // of the feature state.
  EXPECT_FALSE(
      GetBraveMultiContentsView()->contents_container_view_for_web_panel_);

  if (!IsWebPanelEnabled()) {
    // Even web panel feature is disabled, sidebar could have web panel
    // type because it could be added when that feature enabled.
    // In this sitaution, web panel type should work like web type that
    // load its url in a tab.
    // Test it works in that way after adding web panel type.
    auto* sidebar_service =
        SidebarServiceFactory::GetForProfile(browser()->GetProfile());
    GURL item_url("http://foo.bar/");
    sidebar_service->AddItem(
        sidebar::SidebarItem::CreateWebPanelItem(item_url, u"title"));
    EXPECT_NE(tab_model()->GetActiveWebContents()->GetVisibleURL(), item_url);
    // Above item is added at last.
    controller()->OnItemPressed(sidebar_service->items().size() - 1);
    EXPECT_EQ(tab_model()->GetActiveWebContents()->GetVisibleURL(), item_url);

    // Test toggle existing panel doesn't have any issue even web panel type
    // exists.
    auto* panel_ui = SidePanelUI::From(browser());
    panel_ui->Show(SidePanelEntryId::kCustomizeChrome);
    ASSERT_TRUE(
        base::test::RunUntil([&]() { return GetSidePanel()->GetVisible(); }));
    panel_ui->Close();
    ASSERT_TRUE(
        base::test::RunUntil([&]() { return !GetSidePanel()->GetVisible(); }));
    return;
  }

  // Growser-184: the same inherited default as ShowSidebarOnMouseOverTest, one
  // view over. web_panel_on_left_ follows kSidePanelHorizontalAlignment
  // (BraveBrowserView::UpdateSideBarHorizontalAlignment), so with our left
  // default the panel starts on the left and the checks below - which are
  // about the panel on the RIGHT, before the test moves it left itself - were
  // asserting against growser#78 rather than against the layout.
  browser()->GetProfile()->GetPrefs()->SetBoolean(
      prefs::kSidePanelHorizontalAlignment, true);

  GetBraveMultiContentsView()->UseContentsContainerViewForWebPanel();
  auto contents_container_view_for_web_panel =
      GetBraveMultiContentsView()->contents_container_view_for_web_panel_;
  ASSERT_TRUE(contents_container_view_for_web_panel);
  EXPECT_FALSE(contents_container_view_for_web_panel->GetVisible());
  EXPECT_GT(GetBraveMultiContentsView()->web_panel_width_, 0);
  EXPECT_EQ(GetBraveMultiContentsView()->GetWebPanelWidth(), 0);
  EXPECT_EQ(contents_container_view_for_web_panel->width(), 0);
  EXPECT_FALSE(GetBraveMultiContentsView()->web_panel_on_left_);
  EXPECT_EQ(
      GetBraveMultiContentsView()->width(),
      GetBraveMultiContentsView()->GetActiveContentsContainerView()->width());

  contents_container_view_for_web_panel->SetVisible(true);
  EXPECT_GT(GetBraveMultiContentsView()->GetWebPanelWidth(), 0);
  GetBraveMultiContentsView()->InvalidateLayout();
  ASSERT_TRUE(base::test::RunUntil([&]() {
    return contents_container_view_for_web_panel->width() ==
           GetBraveMultiContentsView()->web_panel_width_;
  }));
  // The resize area sits between the contents area and the panel.
  const int resize_area_width =
      GetBraveMultiContentsView()->web_panel_resize_area_for_testing()->width();
  gfx::Point expected_panel_origin = GetBraveMultiContentsView()
                                         ->GetActiveContentsContainerView()
                                         ->bounds()
                                         .top_right();
  expected_panel_origin.Offset(resize_area_width, 0);
  EXPECT_EQ(contents_container_view_for_web_panel->bounds().origin(),
            expected_panel_origin);

  GetBraveMultiContentsView()->SetWebPanelOnLeft(true);
  ASSERT_TRUE(base::test::RunUntil([&]() {
    gfx::Point expected_contents_origin =
        contents_container_view_for_web_panel->bounds().top_right();
    expected_contents_origin.Offset(resize_area_width, 0);
    return expected_contents_origin == GetBraveMultiContentsView()
                                           ->GetActiveContentsContainerView()
                                           ->bounds()
                                           .origin();
  }));

  contents_container_view_for_web_panel->SetVisible(false);

  // To prevent item added bubble launching.
  auto* prefs = browser()->GetProfile()->GetPrefs();
  prefs->SetInteger(sidebar::kSidebarItemAddedFeedbackBubbleShowCount, 3);

  // Add two web panel items and check panel is shown by activating it.
  ASSERT_TRUE(
      ui_test_utils::NavigateToURL(browser(), GURL("https://brave.com/")));
  EXPECT_TRUE(CanAddCurrentActiveTabToSidebar(browser()));
  controller()->AddItemWithCurrentTab();
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), GURL("https://basicattentiontoken.com/")));
  EXPECT_TRUE(CanAddCurrentActiveTabToSidebar(browser()));
  controller()->AddItemWithCurrentTab();
  EXPECT_FALSE(GetBraveMultiContentsView()->IsWebPanelVisible());

  // Activate web panel item and check panel gets visible.
  // We have 1 tabs now and will check another pinned tab is created for web
  // panel.
  auto* tab_strip_model = browser()->tab_strip_model();
  EXPECT_EQ(1, tab_strip_model->count());

  const int web_panel_item_index = model()->GetAllSidebarItems().size() - 1;
  EXPECT_TRUE(
      model()->GetAllSidebarItems()[web_panel_item_index].is_web_panel_type());
  EXPECT_TRUE(model()
                  ->GetAllSidebarItems()[web_panel_item_index - 1]
                  .is_web_panel_type());
  controller()->OnItemPressed(web_panel_item_index - 1);
  EXPECT_TRUE(GetBraveMultiContentsView()->IsWebPanelVisible());
  EXPECT_TRUE(
      contents_container_view_for_web_panel->mini_toolbar()->GetVisible());

  // Activate another web panel and check panel is still visible.
  controller()->OnItemPressed(web_panel_item_index);
  EXPECT_TRUE(GetBraveMultiContentsView()->IsWebPanelVisible());
  EXPECT_TRUE(
      contents_container_view_for_web_panel->mini_toolbar()->GetVisible());

  // Now we have another pinned tab for web panel at 0.
  EXPECT_EQ(2, tab_strip_model->count());
  auto* tab_for_web_panel = tab_strip_model->GetTabAtIndex(0);
  EXPECT_TRUE(tab_for_web_panel->IsPinned());
  EXPECT_FALSE(tab_for_web_panel->IsActivated());
  EXPECT_EQ(tab_for_web_panel->GetContents(),
            web_panel_controller()->panel_contents());

  // Toggle web panel item and check panel gets hidden.
  controller()->OnItemPressed(web_panel_item_index);
  EXPECT_FALSE(web_panel_controller()->panel_contents());
  EXPECT_FALSE(GetBraveMultiContentsView()->IsWebPanelVisible());
  EXPECT_EQ(1, tab_strip_model->count());

  // Open web panel.
  controller()->OnItemPressed(web_panel_item_index);
  EXPECT_TRUE(GetBraveMultiContentsView()->IsWebPanelVisible());
  EXPECT_EQ(2, tab_strip_model->count());
  tab_for_web_panel = tab_strip_model->GetTabAtIndex(0);
  EXPECT_EQ(tab_for_web_panel->GetContents(),
            web_panel_controller()->panel_contents());

  // Web panel contents should be treated as active contents without
  // explicitly forcing focus (avoids macOS focus teardown issues).
  EXPECT_EQ(
      web_panel_controller()->panel_contents(),
      contents_container_view_for_web_panel->contents_view()->GetWebContents());

  // Check tab contents test with split view.
  // Create split view with tab at 1.
  tab_strip_model->ActivateTabAt(1);
  chrome::NewSplitTab(browser(), split_tabs::SplitTabLayout::kSideBySide,
                      split_tabs::SplitTabCreatedSource::kTabContextMenu);
  EXPECT_EQ(2, tab_strip_model->active_index());
  EXPECT_TRUE(tab_strip_model->GetTabAtIndex(1)->IsSplit());
  EXPECT_TRUE(tab_strip_model->GetTabAtIndex(2)->IsSplit());
  EXPECT_FALSE(GetBraveMultiContentsView()->is_web_panel_active_);

  // Cache current inactive split tab contents and check it's not changed for
  // inactive contents view when web panel is activated. Only active contents
  // view is changed to panel's contents as
  // BraveMultiContentsView::GetActiveContentsView() will give panel's contents.
  auto* inactive_split_tab_contents =
      GetBraveMultiContentsView()->GetInactiveContentsView()->GetWebContents();
  tab_strip_model->ActivateTabAt(0);
  EXPECT_TRUE(GetBraveMultiContentsView()->is_web_panel_active_);
  EXPECT_EQ(0, tab_strip_model->active_index());
  EXPECT_EQ(
      web_panel_controller()->panel_contents(),
      GetBraveMultiContentsView()->GetActiveContentsView()->GetWebContents());
  EXPECT_EQ(
      inactive_split_tab_contents,
      GetBraveMultiContentsView()->GetInactiveContentsView()->GetWebContents());

  // Check web panel is closed by closing its pinned tab.
  tab_for_web_panel->Close();
  EXPECT_FALSE(web_panel_controller()->panel_contents());
  EXPECT_FALSE(GetBraveMultiContentsView()->IsWebPanelVisible());
  EXPECT_EQ(2, tab_strip_model->count());
}

INSTANTIATE_TEST_SUITE_P(
    /* no prefix */,
    SidebarBrowserWithWebPanelTest,
    ::testing::Bool());

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, HideSidebarUITest) {  // Growser-gh88
  auto* service = SidebarServiceFactory::GetForProfile(browser()->GetProfile());
  auto* sidebar_container = GetSidebarContainerView();

  // Set to on mouse over and check sidebar ui is not shown.
  service->SetSidebarShowOption(
      SidebarService::ShowSidebarOption::kShowOnMouseOver);
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return sidebar_container->width() == 0; }));

  // Ask to show sidebar ui and check it's shown.
  ShowSidebar();
  const int target_control_view_width =
      GetSidebarControlView()->GetPreferredSize().width();
  EXPECT_GT(target_control_view_width, 0);
  WaitUntil(base::BindLambdaForTesting([&]() {
    return sidebar_container->width() == target_control_view_width;
  }));

  // Ask to hide sidebar ui and check it's not shown.
  HideSidebar();
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return sidebar_container->width() == 0; }));
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, ItemAddedBubbleAnchorViewTest) {
  auto* sidebar_service =
      SidebarServiceFactory::GetForProfile(browser()->GetProfile());
  auto sidebar_items_contents_view = GetSidebarItemsContentsView(controller());
  SetItemAddedBubbleLaunchedCallback(sidebar_items_contents_view);
  size_t lastly_added_item_index = 0;

  // Add item at last.
  item_added_bubble_anchor_ = nullptr;
  sidebar_service->AddItem(sidebar::SidebarItem::CreateWebTabItem(
      GURL("http://foo.bar/"), u"title"));

  // Check item is added at last and check that bubble is anchored to
  // it properly.
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return !!item_added_bubble_anchor_; }));
  lastly_added_item_index = sidebar_items_contents_view->children().size() - 1;
  EXPECT_EQ(item_added_bubble_anchor_,
            sidebar_items_contents_view->children()[lastly_added_item_index]);

  // Add item at index 0.
  item_added_bubble_anchor_ = nullptr;
  sidebar_service->AddItemAtForTesting(
      sidebar::SidebarItem::CreateWebTabItem(GURL("http://foo.bar/"), u"title"),
      0);

  // Check item is added at first and check that bubble is anchored to
  // it properly.
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return !!item_added_bubble_anchor_; }));
  lastly_added_item_index = 0;
  EXPECT_EQ(item_added_bubble_anchor_,
            sidebar_items_contents_view->children()[lastly_added_item_index]);
}

// Growser-182: the legacy block never scrolls here - it always gets its whole
// preferred height (TheLegacyBlockNeverGivesWay), and nothing adds items to it
// since the add button went (Growser-149). AddItemsTillScrollable() waits for
// a scroll that cannot come, so these two ran until the launcher killed them.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, DISABLED_ItemActivatedScrollTest) {
  // To prevent item added bubble launching.
  auto* prefs = browser()->GetProfile()->GetPrefs();
  prefs->SetInteger(sidebar::kSidebarItemAddedFeedbackBubbleShowCount, 3);

  auto bookmark_item_index =
      model()->GetIndexOf(SidebarItem::BuiltInItemType::kBookmarks);
  ASSERT_TRUE(bookmark_item_index.has_value());

  auto* sidebar_service =
      SidebarServiceFactory::GetForProfile(browser()->GetProfile());
  auto* scroll_view = GetSidebarItemsScrollView(controller());

  // Move bookmark item at zero index to make it hidden.
  sidebar_service->MoveItem(*bookmark_item_index, 0);
  bookmark_item_index = 0;
  AddItemsTillScrollable(scroll_view, sidebar_service);

  // Check bookmarks item is hidden.
  EXPECT_TRUE(NeedScrollForItemAt(*bookmark_item_index, scroll_view));

  // Open bookmark panel.
  SidePanelUI::From(browser())->Show(SidePanelEntryId::kBookmarks);

  // Wait till bookmarks item is visible.
  WaitUntil(base::BindLambdaForTesting([&]() {
    return !NeedScrollForItemAt(*bookmark_item_index, scroll_view);
  }));
  EXPECT_TRUE(controller()->IsActiveIndex(bookmark_item_index));
}

// Growser-182: see DISABLED_ItemActivatedScrollTest above.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, DISABLED_ItemAddedScrollTest) {
  // To prevent item added bubble launching.
  auto* prefs = browser()->GetProfile()->GetPrefs();
  prefs->SetInteger(sidebar::kSidebarItemAddedFeedbackBubbleShowCount, 3);

  auto* sidebar_service =
      SidebarServiceFactory::GetForProfile(browser()->GetProfile());
  auto* scroll_view = GetSidebarItemsScrollView(controller());
  auto sidebar_items_contents_view = GetSidebarItemsContentsView(controller());

  AddItemsTillScrollable(scroll_view, sidebar_service);

  // Check first item is not visible in scroll view.
  EXPECT_TRUE(NeedScrollForItemAt(0, scroll_view));

  // After inserting item at index 0, it should be visible as sidebar
  // scrolls to make that new item visible. So last item becomes invisible.
  sidebar_service->AddItemAtForTesting(
      sidebar::SidebarItem::CreateWebTabItem(GURL("https://abcd"), u"title"),
      0);
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return !NeedScrollForItemAt(0, scroll_view); }));

  int last_item_index = sidebar_items_contents_view->children().size() - 1;
  EXPECT_TRUE(NeedScrollForItemAt(last_item_index, scroll_view));

  // After inserting item at last, it should be visible as sidebar
  // scrolls to make that new item visible. So fisrt item becomes invisible.
  last_item_index++;
  sidebar_service->AddItem(sidebar::SidebarItem::CreateWebTabItem(
      GURL("https://abcdefg"), u"title"));
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return !NeedScrollForItemAt(last_item_index, scroll_view); }));
  EXPECT_TRUE(NeedScrollForItemAt(0, scroll_view));
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, PRE_PrefsMigrationTest) {
  // Prepare temporarily changed condition.
  auto* prefs = browser()->GetProfile()->GetPrefs();
  prefs->SetBoolean(sidebar::kSidebarAlignmentChangedTemporarily, true);
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, true);
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, PrefsMigrationTest) {
  // Check all prefs are changed to default.
  auto* prefs = browser()->GetProfile()->GetPrefs();
  EXPECT_TRUE(prefs->FindPreference(prefs::kSidePanelHorizontalAlignment)
                  ->IsDefaultValue());
  EXPECT_TRUE(prefs->FindPreference(prefs::kSidePanelHorizontalAlignment)
                  ->IsDefaultValue());
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, DisabledItemsTest) {
  auto* guest_browser = CreateGuestBrowser();
  auto* controller = sidebar::SidebarController::From(guest_browser);
  auto* model = controller->model();
  for (const auto& item : model->GetAllSidebarItems()) {
    // Check disabled builtin items are not included in guest browser's items
    // list.
    if (item.is_built_in_type()) {
      EXPECT_FALSE(IsDisabledItemForGuest(item.built_in_item_type));
    }
  }

}

// Growser-gh65, Growser-gh77: Incognito windows have the sidebar too, always
// shown, and their pins are their own - neither shared with the regular
// windows nor with another Incognito window.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, IncognitoHasASidebar) {
  ASSERT_TRUE(GetSidebarContainerView()->IsSidebarVisible());
  auto* private_browser = CreateIncognitoBrowser(browser()->GetProfile());
  ASSERT_TRUE(private_browser);
  auto* other_private_browser =
      CreateIncognitoBrowser(browser()->GetProfile());
  ASSERT_TRUE(other_private_browser);

  auto* private_view = static_cast<BraveBrowserView*>(
      BrowserView::GetBrowserViewForBrowser(private_browser));
  ASSERT_TRUE(private_view);
  ASSERT_TRUE(private_view->sidebar_container_view());
  EXPECT_TRUE(private_view->sidebar_container_view()->IsSidebarVisible());
  auto* private_controller = SidebarController::From(private_browser);
  ASSERT_TRUE(private_controller);
  auto* toolbar = static_cast<BraveToolbarView*>(private_view->toolbar());
  ASSERT_TRUE(toolbar);
  ASSERT_TRUE(toolbar->side_panel_button());
  // Growser-gh88: the toolbar button toggles the sidebar, Incognito included.
  EXPECT_TRUE(toolbar->side_panel_button()->GetVisible());
  EXPECT_TRUE(chrome::IsCommandEnabled(private_browser, IDC_TOGGLE_SIDEBAR));

  const int regular_pins = tab_model()->IndexOfFirstNonPinnedTab();
  auto* private_model = private_browser->tab_strip_model();
  ASSERT_EQ(0, private_model->IndexOfFirstNonPinnedTab());
  chrome::AddTabAt(private_browser, GURL(url::kAboutBlankURL), -1, true);
  private_model->SetTabPinned(private_model->active_index(), true);
  ASSERT_EQ(1, private_model->IndexOfFirstNonPinnedTab());
  EXPECT_TRUE(base::test::RunUntil([&] {
    return private_controller->pinned_tab_count_hosted_by_sidebar() == 1;
  }));
  EXPECT_EQ(regular_pins, tab_model()->IndexOfFirstNonPinnedTab());
  EXPECT_EQ(
      0, other_private_browser->tab_strip_model()->IndexOfFirstNonPinnedTab());

  // The native Bookmarks panel is still available when opened explicitly.
  auto* panel = SidePanelUI::From(private_browser);
  ASSERT_TRUE(panel);
  panel->Show(SidePanelEntryId::kBookmarks);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return panel->GetCurrentEntryId() == SidePanelEntryId::kBookmarks;
  }));
  EXPECT_TRUE(panel->IsSidePanelShowing());
}

class MockSidebarModelObserver : public SidebarModel::Observer {
 public:
  MockSidebarModelObserver() = default;
  ~MockSidebarModelObserver() override = default;

  MOCK_METHOD(void,
              OnItemAdded,
              (const SidebarItem& item, size_t index, bool user_gesture),
              (override));
  MOCK_METHOD(void,
              OnItemMoved,
              (const SidebarItem& item, size_t from, size_t to),
              (override));
  MOCK_METHOD(void, OnItemRemoved, (size_t index), (override));
  MOCK_METHOD(void,
              OnActiveIndexChanged,
              (std::optional<size_t> old_index,
               std::optional<size_t> new_index),
              (override));
  MOCK_METHOD(void,
              OnItemUpdated,
              (const SidebarItem& item, const SidebarItemUpdate& update),
              (override));
  MOCK_METHOD(void,
              OnFaviconUpdatedForItem,
              (const SidebarItem& item, const gfx::ImageSkia& image),
              (override));
};

#if BUILDFLAG(ENABLE_AI_CHAT)
class SidebarBrowserTestWithkSidebarShowAlwaysOnStable
    : public testing::WithParamInterface<bool>,
      public SidebarBrowserTest {
 public:
  SidebarBrowserTestWithkSidebarShowAlwaysOnStable() {
    if (GetParam()) {
      feature_list_.InitAndEnableFeatureWithParameters(
          sidebar::features::kSidebarShowAlwaysOnStable,
          {{"open_one_shot_leo_panel", "true"}});
    } else {
      feature_list_.InitAndEnableFeature(
          sidebar::features::kSidebarShowAlwaysOnStable);
    }
  }
  ~SidebarBrowserTestWithkSidebarShowAlwaysOnStable() override = default;

  void SetUp() override { SidebarBrowserTest::SetUp(); }

  void TearDown() override { SidebarBrowserTest::TearDown(); }

  // This test verifies the default show option, so the shared setup must not
  // write one.
  bool ShouldForceShowAlwaysOption() const override { return false; }

  void SetUpCommandLine(base::CommandLine* command_line) override {
    SidebarBrowserTest::SetUpCommandLine(command_line);
    command_line->AppendSwitch(switches::kDontShowSidebarOnNonStable);
    command_line->AppendSwitch(switches::kForceFirstRun);
  }

  base::test::ScopedFeatureList feature_list_;
  testing::NiceMock<MockSidebarModelObserver> observer_;
  base::ScopedObservation<SidebarModel, SidebarModel::Observer> observation_{
      &observer_};
};

IN_PROC_BROWSER_TEST_P(SidebarBrowserTestWithkSidebarShowAlwaysOnStable,
                       SidebarShowAlwaysTest) {
  auto* sidebar_service =
      SidebarServiceFactory::GetForProfile(browser()->GetProfile());
  EXPECT_EQ(SidebarService::ShowSidebarOption::kShowAlways,
            sidebar_service->GetSidebarShowOption());

  observation_.Observe(model());

  // Check one shot Leo panel is opened or not based on test parameter.
  if (GetParam()) {
    // If Leo panel is opened, panel active index is changed.
    EXPECT_CALL(observer_, OnActiveIndexChanged(testing::_, testing::_))
        .Times(1);
  } else {
    EXPECT_CALL(observer_, OnActiveIndexChanged(testing::_, testing::_))
        .Times(0);
  }

  // Need to make sure template url service is loaded before testing one-shot
  // leo panel open. As we don't want to show one-shot leo panel open for
  // SERP, SidebarTabHelper uses template url service for checking current
  // url is SERP page or not. If template url service is not loaded, it just
  // does early return w/o opening leo panel.
  // See SidebarTabHelper::PrimaryPageChanged() for more details.
  auto* service =
      TemplateURLServiceFactory::GetForProfile(browser()->GetProfile());
  search_test_utils::WaitForTemplateURLServiceToLoad(service);

  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("https://www.brave.com/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));

  auto* panel_ui = SidePanelUI::From(browser());
  if (GetParam()) {
    // Wait till browser has active panel.
    WaitUntil(base::BindLambdaForTesting(
        [&]() { return !!panel_ui->GetCurrentEntryId(); }));

    EXPECT_EQ(SidePanelEntryId::kChatUI, panel_ui->GetCurrentEntryId());
  }
  testing::Mock::VerifyAndClearExpectations(&observer_);

  panel_ui->Close();
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return !panel_ui->IsSidePanelShowing(); }));

  // Check one shot panel is not opened anymore.
  EXPECT_CALL(observer_, OnActiveIndexChanged(testing::_, testing::_)).Times(0);
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("https://www.brave.com/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  EXPECT_FALSE(panel_ui->IsSidePanelShowing());
  testing::Mock::VerifyAndClearExpectations(&observer_);

  observation_.Reset();
}

INSTANTIATE_TEST_SUITE_P(
    /* no prefix */,
    SidebarBrowserTestWithkSidebarShowAlwaysOnStable,
    ::testing::Bool());
#endif  // BUILDFLAG(ENABLE_AI_CHAT)

#if BUILDFLAG(ENABLE_PLAYLIST)
class SidebarBrowserTestWithPlaylist : public SidebarBrowserTest {
 public:
  SidebarBrowserTestWithPlaylist() {
    feature_list_.InitAndEnableFeature(playlist::features::kPlaylist);
  }
  ~SidebarBrowserTestWithPlaylist() override = default;

  base::test::ScopedFeatureList feature_list_;
};

IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWithPlaylist, Incognito) {
  // There should be no crash with incognito.
  auto* private_browser = CreateIncognitoBrowser(browser()->GetProfile());
  ASSERT_TRUE(private_browser);

  auto* sidebar_service =
      SidebarServiceFactory::GetForProfile(private_browser->GetProfile());
  const auto& items = sidebar_service->items();
  auto iter = std::ranges::find_if(items, [](const auto& item) {
    return item.type == SidebarItem::Type::kTypeBuiltIn &&
           item.built_in_item_type == SidebarItem::BuiltInItemType::kPlaylist;
  });

  // Check playlist item is not included in private window.
  EXPECT_EQ(iter, items.end());

  // Try Adding an item
  sidebar_service->AddItem(sidebar::SidebarItem::CreateWebTabItem(
      GURL("http://foo.bar/"), u"title"));

  // Try moving an item
  sidebar_service->MoveItem(sidebar_service->items().size() - 1, 0);

  // Try Remove an item
  sidebar_service->RemoveItemAt(0);
}
#endif  // BUILDFLAG(ENABLE_PLAYLIST)

#if BUILDFLAG(ENABLE_AI_CHAT)

// Fixture for the tab-scoped (non-global) AI Chat sidebar panel. The
// TabSpecific tests below rely on the AI Chat sidebar item being a tab-specific
// entry, which only happens when kAIChatGlobalSidePanelEverywhere is disabled —
// with the global side panel feature on, AI Chat is registered as a global
// entry.
class SidebarBrowserTestWithTabSpecificAIChat : public SidebarBrowserTest {
 public:
  SidebarBrowserTestWithTabSpecificAIChat() {
    feature_list_.InitWithFeatures(
        /*enabled_features=*/{ai_chat::features::kAIChat},
        /*disabled_features=*/
        {ai_chat::features::kAIChatGlobalSidePanelEverywhere});
  }
  ~SidebarBrowserTestWithTabSpecificAIChat() override = default;

  base::test::ScopedFeatureList feature_list_;
};

IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWithTabSpecificAIChat,
                       TabSpecificPanel) {
  // Collect item indexes for test
  constexpr auto kGlobalItemType = SidebarItem::BuiltInItemType::kBookmarks;
  constexpr auto kTabSpecificItemType = SidebarItem::BuiltInItemType::kChatUI;
  auto global_item_index = model()->GetIndexOf(kGlobalItemType);
  ASSERT_TRUE(global_item_index.has_value());
  auto tab_specific_item_index = model()->GetIndexOf(kTabSpecificItemType);
  ASSERT_TRUE(tab_specific_item_index.has_value());

  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("chrome://newtab/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ASSERT_EQ(tab_model()->count(), 2);

  // Open contextual panel from Tab 0.
  tab_model()->ActivateTabAt(0);
  SimulateSidebarItemClickAt(tab_specific_item_index.value());
  EXPECT_EQ(model()->active_index(), tab_specific_item_index);

  // Delete Tab 0 and check model doesn't have active index.
  tab_model()->DetachAndDeleteWebContentsAt(0);
  EXPECT_FALSE(!!model()->active_index());
  ASSERT_EQ(tab_model()->count(), 1);

  // Create two more tab for test below.
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("chrome://newtab/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("chrome://newtab/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ASSERT_EQ(tab_model()->count(), 3);

  // Open a "global" panel from Tab 0
  tab_model()->ActivateTabAt(0);
  SimulateSidebarItemClickAt(global_item_index.value());
  // Open a "tab specific" panel from Tab 1
  tab_model()->ActivateTabAt(1);
  SimulateSidebarItemClickAt(tab_specific_item_index.value());
  // Tab Specific panel should be open when Tab 1 is active
  EXPECT_EQ(model()->active_index(), tab_specific_item_index);
  // Global panel should be open when Tab 0 is active
  tab_model()->ActivateTabAt(0);
  EXPECT_EQ(model()->active_index(), global_item_index);
  // Global panel should be open when Tab 2 is active
  tab_model()->ActivateTabAt(2);
  EXPECT_EQ(model()->active_index(), global_item_index);
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWithTabSpecificAIChat,
                       TabSpecificPanelAndUnManagedPanel) {
  // Collect item indexes for test and remove global item.
  constexpr auto kGlobalItemType = SidebarItem::BuiltInItemType::kBookmarks;
  constexpr auto kTabSpecificItemType = SidebarItem::BuiltInItemType::kChatUI;
  auto global_item_index = model()->GetIndexOf(kGlobalItemType);
  ASSERT_TRUE(global_item_index.has_value());
  SidebarServiceFactory::GetForProfile(browser()->GetProfile())
      ->RemoveItemAt(*global_item_index);
  EXPECT_FALSE(!!model()->GetIndexOf(SidebarItem::BuiltInItemType::kBookmarks));

  auto tab_specific_item_index = model()->GetIndexOf(kTabSpecificItemType);
  ASSERT_TRUE(tab_specific_item_index.has_value());
  // Open 2 more tabs
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("chrome://newtab/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("chrome://newtab/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ASSERT_EQ(tab_model()->count(), 3);

  // Open a unmanaged "global" panel from Tab 0
  tab_model()->ActivateTabAt(0);
  auto* panel_ui = SidePanelUI::From(browser());
  panel_ui->Show(SidePanelEntryId::kBookmarks);
  // Wait till sidebar show ends.
  WaitUntil(base::BindLambdaForTesting([&]() {
    return GetSidePanel()->width() >=
           SidePanelEntry::kSidePanelDefaultContentWidth;
  }));
  // Unmanaged entry becomes managed when its panel is shown
  // and it becomes active item.
  EXPECT_TRUE(model()->active_index().has_value());
  EXPECT_EQ(model()->active_index(),
            model()->GetIndexOf(SidebarItem::BuiltInItemType::kBookmarks));

  // Open a "tab specific" panel from Tab 1
  tab_model()->ActivateTabAt(1);
  SimulateSidebarItemClickAt(tab_specific_item_index.value());
  EXPECT_EQ(SidePanelEntryId::kChatUI, panel_ui->GetCurrentEntryId());
  EXPECT_TRUE(GetSidePanel()->GetVisible());
  // Tab Specific panel should be open when Tab 1 is active
  EXPECT_EQ(model()->active_index(), tab_specific_item_index);

  // Global panel should be open when Tab 0 is active
  tab_model()->ActivateTabAt(0);
  EXPECT_EQ(SidePanelEntryId::kBookmarks, panel_ui->GetCurrentEntryId());
  EXPECT_TRUE(model()->active_index().has_value());
  EXPECT_EQ(model()->active_index(),
            model()->GetIndexOf(SidebarItem::BuiltInItemType::kBookmarks));

  // Global panel should be open when Tab 2 is active
  tab_model()->ActivateTabAt(2);
  EXPECT_EQ(SidePanelEntryId::kBookmarks, panel_ui->GetCurrentEntryId());
  EXPECT_TRUE(model()->active_index().has_value());
  EXPECT_EQ(model()->active_index(),
            model()->GetIndexOf(SidebarItem::BuiltInItemType::kBookmarks));

  // Check tab specific panel item is still activated after moving to another
  // browser.
  tab_model()->ActivateTabAt(1);
  EXPECT_EQ(model()->active_index(), tab_specific_item_index);

  auto* browser2 = CreateBrowser(browser()->GetProfile());
  auto* browser2_model = sidebar::SidebarController::From(browser2)->model();
  auto* browser2_tab_model = browser2->tab_strip_model();

  auto detached_tab = tab_model()->DetachTabAtForInsertion(1);
  browser2_tab_model->AppendTab(std::move(detached_tab), /* foreground */ true);
  EXPECT_EQ(browser2_model->active_index(),
            browser2_model->GetIndexOf(SidebarItem::BuiltInItemType::kChatUI));
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWithTabSpecificAIChat,
                       TabSpecificPanelIdxChange) {
  // Collect item indexes for test
  constexpr auto kGlobalItemType = SidebarItem::BuiltInItemType::kBookmarks;
  constexpr auto kTabSpecificItemType = SidebarItem::BuiltInItemType::kChatUI;
  auto global_item_index = model()->GetIndexOf(kGlobalItemType);
  ASSERT_TRUE(global_item_index.has_value());
  auto tab_specific_item_index = model()->GetIndexOf(kTabSpecificItemType);
  ASSERT_TRUE(tab_specific_item_index.has_value());
  // Open 2 more tabs
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("chrome://newtab/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("chrome://newtab/"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ASSERT_EQ(tab_model()->count(), 3);
  // Open a "global" panel from Tab 0
  tab_model()->ActivateTabAt(0);
  SimulateSidebarItemClickAt(global_item_index.value());
  // Open a "tab specific" panel from Tab 1
  tab_model()->ActivateTabAt(1);
  SimulateSidebarItemClickAt(tab_specific_item_index.value());
  // Move global item
  size_t new_global_item_index = (global_item_index > 0u) ? 0u : 1u;
  SidebarServiceFactory::GetForProfile(browser()->GetProfile())
      ->MoveItem(global_item_index.value(), new_global_item_index);
  tab_specific_item_index = model()->GetIndexOf(kTabSpecificItemType);
  // Tab Specific panel should be open when Tab 1 is active
  EXPECT_EQ(model()->active_index(), tab_specific_item_index);
  // Global panel should be open when Tab 0 is active
  tab_model()->ActivateTabAt(0);
  EXPECT_EQ(model()->active_index(), new_global_item_index);
  // Global panel should be open when Tab 2 is active
  tab_model()->ActivateTabAt(2);
  EXPECT_EQ(model()->active_index(), new_global_item_index);
}

#endif  // BUILDFLAG(ENABLE_AI_CHAT)

// Growser-151: the default the product actually ships. Upstream starts the
// sidebar on the right and every test around this one now sets the alignment
// it needs, so without this nothing states the default at all - and a lost
// default is exactly the kind of change that reaches a user unannounced.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, StartsOnTheLeftByDefault) {
  EXPECT_TRUE(IsSidebarUIOnLeft());
  EXPECT_FALSE(browser()->GetProfile()->GetPrefs()->GetBoolean(
      prefs::kSidePanelHorizontalAlignment));
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, SidebarRightSideTest) {
  // Growser-151: the right is UPSTREAM's default. Growser starts the sidebar
  // on the left (brave_profile_prefs.cc), and this test is about the
  // right-hand layout - so it asks for that layout instead of assuming it.
  browser()->GetProfile()->GetPrefs()->SetBoolean(
      prefs::kSidePanelHorizontalAlignment, true);
  ASSERT_FALSE(IsSidebarUIOnLeft());

  brave::ToggleVerticalTabStrip(browser());
  ASSERT_TRUE(
      VerticalTabController::From(browser())->ShouldShowBraveVerticalTabs());

  auto* prefs = browser()->GetProfile()->GetPrefs();
  auto* vertical_tabs_container = GetVerticalTabsContainer();
  views::View* sidebar_container = GetSidebarContainerView();

  // Check if vertical tabs is located at first and sidebar is located on the
  // right side.
  EXPECT_LT(vertical_tabs_container->GetBoundsInScreen().x(),
            sidebar_container->GetBoundsInScreen().x());

  // Changed to sidebar on left side.
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, false);
  EXPECT_TRUE(IsSidebarUIOnLeft());

  int expected_sidebar_x = vertical_tabs_container->GetBoundsInScreen().right();
  if (BraveContentsViewUtil::GetRoundedCornersWebViewMargin(browser())) {
    expected_sidebar_x += 1;
  }

  // Check if vertical tabs is located first and sidebar is following it.
  EXPECT_EQ(sidebar_container->GetBoundsInScreen().x(), expected_sidebar_x);

  // Check sidebar position option is synced between normal and private window.
  auto* private_browser = CreateIncognitoBrowser(browser()->GetProfile());
  auto* private_prefs = private_browser->GetProfile()->GetPrefs();
  EXPECT_EQ(prefs->GetBoolean(prefs::kSidePanelHorizontalAlignment),
            private_prefs->GetBoolean(prefs::kSidePanelHorizontalAlignment));
  EXPECT_FALSE(prefs->GetBoolean(prefs::kSidePanelHorizontalAlignment));
  private_prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, true);
  EXPECT_TRUE(prefs->GetBoolean(prefs::kSidePanelHorizontalAlignment));
}

// Three fixes work together:
//   - SetMirrored(false) on SidebarControlView prevents
//     the Views framework from flipping internal layout in RTL.
//   - SetFlipCanvasOnPaintForRTLUI(false) on buttons prevents icon flipping.
//   - BraveBrowserViewTabbedLayoutImpl flips the alignment pref into a
//     leading-edge boolean in stored coordinates (IsSideBarLeading), so the
//     sidebar renders on the visual side the user chose in RTL.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, SidebarLayoutInRTLTest) {
  auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser());
  auto* sidebar_container = GetSidebarContainerView();
  auto* panel = GetSidePanel();
  panel->DisableAnimationsForTesting();
  auto* contents_view = browser_view->contents_container();
  auto* prefs = browser()->GetProfile()->GetPrefs();

  // --- Right-aligned sidebar ---
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, true);
  ASSERT_FALSE(IsSidebarUIOnLeft());

  // Needs invalidation to apply RTL mode layout.
  base::i18n::ScopedRTLForTesting scoped_rtl(/*rtl=*/true);
  browser_view->InvalidateLayout();
  RunScheduledLayouts();

  // Mirrored bounds are the visual positions in RTL: the sidebar must stay on
  // the visual right, matching the user's alignment pref.
  EXPECT_LE(contents_view->GetMirroredBounds().right(),
            sidebar_container->GetMirroredBounds().x());

  // Open the side panel to verify panel/control positioning.
  chrome::BrowserCommandController::From(browser())->ExecuteCommand(
      IDC_TOGGLE_SIDEBAR);
  RunScheduledLayouts();
  ASSERT_TRUE(base::test::RunUntil([&]() {
    // panel can have border insets.
    return panel->width() >= SidePanelEntry::kSidePanelDefaultContentWidth;
  }));

  // Mirrored bounds are the visual positions in RTL:
  // panel must stay on the visual left.
  EXPECT_LE(panel->GetMirroredBounds().right(),
            sidebar_container->GetMirroredBounds().x());

  // --- Left-aligned sidebar in RTL mode ---
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, false);
  ASSERT_TRUE(IsSidebarUIOnLeft());
  RunScheduledLayouts();

  // Mirrored bounds are the visual positions in RTL:
  // panel must stay on the visual right.
  EXPECT_LE(sidebar_container->GetMirroredBounds().right(),
            panel->GetMirroredBounds().x());

  // Mirrored bounds are the visual positions in RTL: the sidebar must stay on
  // the visual left, matching the user's alignment pref.
  EXPECT_LE(sidebar_container->GetMirroredBounds().right(),
            contents_view->GetMirroredBounds().x());
}

// The upstream side panel is a direct child of browser_view, positioned
// by CalculateSideBarLayout.  Verify that when the panel is open it sits
// between the contents container and the sidebar control, NOT outside it.
// Covers: right-side, left-side, and VT+sidebar on the same side (regression
// for the vtab_width gap bug fixed in ComputeAdjustedPanelBounds).
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, PanelPositionTest) {
  auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser());
  auto* panel = browser_view->side_panel();
  panel->DisableAnimationsForTesting();
  SidebarContainerView* sidebar = GetSidebarContainerView();
  auto* prefs = browser()->GetProfile()->GetPrefs();
  auto* panel_ui = SidePanelUI::From(browser());

  SidePanelUI::From(browser())->Toggle();
  RunScheduledLayouts();
  ASSERT_TRUE(
      base::test::RunUntil([&]() { return panel_ui->IsSidePanelShowing(); }));

  ASSERT_TRUE(panel->GetVisible());
  ASSERT_TRUE(sidebar->IsSidebarVisible());

  // --- Sidebar on right. Growser-151: growser's default is the left, so the
  // right-hand half of this test sets the alignment it measures.
  browser()->GetProfile()->GetPrefs()->SetBoolean(
      prefs::kSidePanelHorizontalAlignment, true);
  RunScheduledLayouts();
  ASSERT_FALSE(sidebar->sidebar_on_left());

  auto* contents = browser_view->contents_container();

  // Panel sits immediately left of the sidebar control:
  //   [contents] [panel] [sidebar_control]
  ASSERT_TRUE(base::test::RunUntil(
      [&]() { return panel->bounds().right() == sidebar->bounds().x(); }));

  // Panel top must align with the contents container — the upstream layout
  // offsets the panel -1px to overlap the toolbar separator; Brave removes
  // that offset so the separator is fully visible.
  ASSERT_TRUE(base::test::RunUntil(
      [&]() { return panel->bounds().y() == contents->bounds().y(); }));

  // --- Sidebar on left (kSidePanelHorizontalAlignment = false)
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, false);
  RunScheduledLayouts();

  ASSERT_TRUE(sidebar->sidebar_on_left());

  // Panel sits immediately right of the sidebar control:
  //   [sidebar_control] [panel] [contents]
  EXPECT_EQ(sidebar->bounds().right(), panel->bounds().x())
      << "sidebar=" << sidebar->bounds().ToString()
      << " panel=" << panel->bounds().ToString();

  EXPECT_EQ(panel->bounds().y(), contents->bounds().y())
      << "panel y=" << panel->bounds().y()
      << " contents y=" << contents->bounds().y();

  // --- VT and sidebar on the same left side (VT left by default, sidebar
  // left). Before the fix, the panel was misplaced by vtab_width, leaving a gap
  // between the panel and the contents container.
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, false);
  brave::ToggleVerticalTabStrip(browser());
  ASSERT_TRUE(
      VerticalTabController::From(browser())->ShouldShowBraveVerticalTabs());
  // VT defaults to left (kVerticalTabsOnRight = false).
  ASSERT_FALSE(VerticalTabController::From(browser())->IsVerticalTabOnRight());
  RunScheduledLayouts();

  ASSERT_TRUE(sidebar->sidebar_on_left());

  // Panel sits immediately right of the sidebar control; no gap to contents.
  //   [VT] [sidebar_control] [panel] [contents]
  EXPECT_EQ(sidebar->bounds().right(), panel->bounds().x())
      << "sidebar=" << sidebar->bounds().ToString()
      << " panel=" << panel->bounds().ToString();
  EXPECT_EQ(panel->bounds().y(), contents->bounds().y())
      << "panel y=" << panel->bounds().y()
      << " contents y=" << contents->bounds().y();

  // --- VT and sidebar on the same right side (VT right, sidebar right).
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, true);
  prefs->SetBoolean(brave_tabs::kVerticalTabsOnRight, true);
  ASSERT_TRUE(VerticalTabController::From(browser())->IsVerticalTabOnRight());
  RunScheduledLayouts();

  ASSERT_FALSE(sidebar->sidebar_on_left());

  // Panel sits immediately left of the sidebar control; no gap to contents.
  //   [contents] [panel] [sidebar_control] [VT]
  EXPECT_EQ(panel->bounds().right(), sidebar->bounds().x())
      << "panel=" << panel->bounds().ToString()
      << " sidebar=" << sidebar->bounds().ToString();
  EXPECT_EQ(panel->bounds().y(), contents->bounds().y())
      << "panel y=" << panel->bounds().y()
      << " contents y=" << contents->bounds().y();
}

// Verify that the sidebar item active state in SidebarModel is updated:
// - When clicking a panel item via the sidebar UI.
// - When the side panel is opened or closed via the side panel UI directly
//   (e.g. toolbar toggle button), which bypasses SidebarController.
//   SidebarContainerView does not monitor panel show/hide events, so
//   BraveSidePanelCoordinator updates the active state in Show() and Close().
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, SidebarActiveItemStateSync) {
  auto* panel_ui = SidePanelUI::From(browser());
  panel_ui->DisableAnimationsForTesting();

  const auto bookmark_item_index =
      model()->GetIndexOf(SidebarItem::BuiltInItemType::kBookmarks);
  ASSERT_TRUE(bookmark_item_index.has_value());

  // Initially no item is active.
  EXPECT_FALSE(model()->active_index());

  // Clicking a panel item via the sidebar UI activates it in the model.
  SimulateSidebarItemClickAt(*bookmark_item_index);
  EXPECT_EQ(model()->active_index(), bookmark_item_index);

  // Deactivate by closing the panel.
  panel_ui->Close();
  ASSERT_TRUE(base::test::RunUntil(
      [&]() { return !model()->active_index().has_value(); }));

  // Opening the side panel via the panel UI (e.g. toolbar toggle button path)
  // also activates the corresponding sidebar item in the model.
  panel_ui->Show(SidePanelEntryId::kBookmarks);
  ASSERT_TRUE(base::test::RunUntil(
      [&]() { return controller()->IsActiveIndex(bookmark_item_index); }));

  // Closing the side panel via the panel UI deactivates the item in the model.
  panel_ui->Close();
  ASSERT_TRUE(base::test::RunUntil(
      [&]() { return !model()->active_index().has_value(); }));

  // Toggling the panel open (as the toolbar button does) activates the
  // last-used sidebar item in the model.
  panel_ui->Toggle();
  ASSERT_TRUE(base::test::RunUntil(
      [&]() { return controller()->IsActiveIndex(bookmark_item_index); }));

  // Wait for the panel to be fully shown before toggling closed, so that
  // BraveSidePanelCoordinator::Toggle() sees IsSidePanelShowing() == true
  // and takes the close branch instead of the show branch.
  ASSERT_TRUE(
      base::test::RunUntil([&]() { return panel_ui->IsSidePanelShowing(); }));

  // Toggling the panel closed deactivates the item in the model.
  panel_ui->Toggle();
  ASSERT_TRUE(base::test::RunUntil(
      [&]() { return !model()->active_index().has_value(); }));
}

// Verify the Brave-styled side panel header is attached for reading list and
// bookmarks and absent for other entries.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, BraveSidePanelHeaderTest) {
  auto* panel_ui = SidePanelUI::From(browser());
  auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser());
  auto* side_panel = browser_view->side_panel();
  side_panel->DisableAnimationsForTesting();

  // Reading list: Brave header attached.
  panel_ui->Show(SidePanelEntryId::kReadingList);
  ASSERT_TRUE(base::test::RunUntil([&]() {
    return panel_ui->IsSidePanelEntryShowing(
        SidePanelEntry::Key(SidePanelEntryId::kReadingList));
  }));
  EXPECT_NE(nullptr, side_panel->GetHeaderView<BraveSidePanelHeader>())
      << "BraveSidePanelHeader should be attached for the reading list panel";

  // Bookmarks: Brave header attached.
  panel_ui->Show(SidePanelEntryId::kBookmarks);
  ASSERT_TRUE(base::test::RunUntil([&]() {
    return panel_ui->IsSidePanelEntryShowing(
        SidePanelEntry::Key(SidePanelEntryId::kBookmarks));
  }));
  EXPECT_NE(nullptr, side_panel->GetHeaderView<BraveSidePanelHeader>())
      << "BraveSidePanelHeader should be attached for the bookmarks panel";

  // CustomizeChrome: no Brave header (the previous one must be cleared when
  // switching to an entry that doesn't request a Brave header).
  panel_ui->Show(SidePanelEntryId::kCustomizeChrome);
  ASSERT_TRUE(base::test::RunUntil([&]() {
    return panel_ui->IsSidePanelEntryShowing(
        SidePanelEntry::Key(SidePanelEntryId::kCustomizeChrome));
  }));
  EXPECT_EQ(nullptr, side_panel->GetHeaderView<BraveSidePanelHeader>())
      << "BraveSidePanelHeader should not be attached for CustomizeChrome";
}

namespace {

// Asserts layer-backed content children carry the expected corner radii.
// Children without compositor layers (the typical WebView holder path) are
// silently skipped; their corners can't be observed via public API.
void ExpectContentChildLayerCorners(SidePanel* panel,
                                    const gfx::RoundedCornersF& expected,
                                    const base::Location& loc = FROM_HERE) {
  SCOPED_TRACE(loc.ToString());
  for (const auto child : panel->GetContentParentView()->children()) {
    if (child->layer()) {
      EXPECT_EQ(expected, child->layer()->rounded_corner_radii());
    }
  }
}

}  // namespace

// Verify that content corner radii stay correct across three triggers:
//   (a) panel type change (header ↔ no-header entry),
//   (b) rounded-corners pref toggle while the panel is open,
//   (c) panel reopened after the pref changed while it was closed.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest,
                       PanelContentCornersUpdateOnStateChange) {
  auto* panel_ui = SidePanelUI::From(browser());
  auto* side_panel =
      BrowserView::GetBrowserViewForBrowser(browser())->side_panel();
  auto* prefs = browser()->GetProfile()->GetPrefs();
  side_panel->DisableAnimationsForTesting();
  prefs->SetBoolean(kWebViewRoundedCorners, true);

  const int r = views::LayoutProvider::Get()->GetCornerRadiusMetric(
      kRoundedCornersBorderRadius);
  const gfx::RoundedCornersF flat_top(0, 0, r, r);
  const gfx::RoundedCornersF all_round(r);
  const gfx::RoundedCornersF none;

  auto wait_for_entry = [&](SidePanelEntryId id,
                            const base::Location& loc = FROM_HERE) {
    SCOPED_TRACE(loc.ToString());
    ASSERT_TRUE(base::test::RunUntil([&]() {
      return panel_ui->IsSidePanelEntryShowing(SidePanelEntry::Key(id));
    }));
  };

  // (a) Panel type change -----------------------------------------------

  // Bookmarks has a Brave header → top corners must be flat.
  panel_ui->Show(SidePanelEntryId::kBookmarks);
  wait_for_entry(SidePanelEntryId::kBookmarks);
  EXPECT_NE(nullptr, side_panel->GetHeaderView<views::View>());
  EXPECT_EQ(flat_top, brave::GetPanelContentsRoundedCorners(browser_view()));
  ExpectContentChildLayerCorners(side_panel, flat_top);

  // CustomizeChrome has no Brave header → all corners must be round.
  panel_ui->Show(SidePanelEntryId::kCustomizeChrome);
  wait_for_entry(SidePanelEntryId::kCustomizeChrome);
  EXPECT_EQ(nullptr, side_panel->GetHeaderView<views::View>());
  EXPECT_EQ(all_round, brave::GetPanelContentsRoundedCorners(browser_view()));
  ExpectContentChildLayerCorners(side_panel, all_round);

  // Back to bookmarks → flat top again.
  panel_ui->Show(SidePanelEntryId::kBookmarks);
  wait_for_entry(SidePanelEntryId::kBookmarks);
  EXPECT_NE(nullptr, side_panel->GetHeaderView<views::View>());
  EXPECT_EQ(flat_top, brave::GetPanelContentsRoundedCorners(browser_view()));
  ExpectContentChildLayerCorners(side_panel, flat_top);

  // (b) Pref change while panel is open ---------------------------------

  // Pref OFF: no corners regardless of header (UpdateBorder() path).
  prefs->SetBoolean(kWebViewRoundedCorners, false);
  EXPECT_EQ(none, brave::GetPanelContentsRoundedCorners(browser_view()));
  ExpectContentChildLayerCorners(side_panel, none);

  // Pref ON again: flat top (bookmarks has header).
  prefs->SetBoolean(kWebViewRoundedCorners, true);
  EXPECT_EQ(flat_top, brave::GetPanelContentsRoundedCorners(browser_view()));
  ExpectContentChildLayerCorners(side_panel, flat_top);

  // (c) Panel reopened after pref changed while closed ------------------

  panel_ui->Close();
  ASSERT_TRUE(
      base::test::RunUntil([&]() { return !side_panel->GetVisible(); }));

  // Toggle pref while the panel is hidden.
  prefs->SetBoolean(kWebViewRoundedCorners, false);

  // Reopen — Open() must re-apply corners with the new pref value.
  panel_ui->Show(SidePanelEntryId::kBookmarks);
  wait_for_entry(SidePanelEntryId::kBookmarks);
  EXPECT_EQ(none, brave::GetPanelContentsRoundedCorners(browser_view()));
  ExpectContentChildLayerCorners(side_panel, none);
}

// Verify that toggling the sidebar UI's visibility while a panel is open
// re-applies the panel's content corners. SidebarContainerView runs a
// visibility-changed callback (wired to BraveBrowserView::UpdateBorder() on the
// panel), so the inner bottom corner flips between the regular radius (sidebar
// visible) and the window-corner radius (sidebar hidden, panel flush with the
// window edge) without any other trigger. The inner bottom corner is the
// lower-right for a right-aligned panel and the lower-left for a left-aligned
// panel, so the cycle is exercised under both alignments. Each step checks both
// the helper's computed corners and the corners actually applied to the content
// child layers.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest,
                       PanelContentCornersFollowSidebarVisibility) {
  auto* panel_ui = SidePanelUI::From(browser());
  auto* side_panel = browser_view()->side_panel();
  auto* prefs = browser()->GetProfile()->GetPrefs();
  auto* service = SidebarServiceFactory::GetForProfile(browser()->GetProfile());
  side_panel->DisableAnimationsForTesting();
  prefs->SetBoolean(kWebViewRoundedCorners, true);

  const int r = views::LayoutProvider::Get()->GetCornerRadiusMetric(
      kRoundedCornersBorderRadius);
  const int rw = views::LayoutProvider::Get()->GetCornerRadiusMetric(
      kRoundedCornersBorderRadiusAtWindowCorner);

  // Open a panel with a Brave header, so the top corners are flat and only the
  // inner bottom corner varies with sidebar visibility.
  panel_ui->Show(SidePanelEntryId::kBookmarks);
  ASSERT_TRUE(base::test::RunUntil([&]() {
    return panel_ui->IsSidePanelEntryShowing(
        SidePanelEntry::Key(SidePanelEntryId::kBookmarks));
  }));

  // Asserts both the computed corners and the corners applied to content
  // layers.
  auto expect_corners = [&](const gfx::RoundedCornersF& expected,
                            const base::Location& loc = FROM_HERE) {
    SCOPED_TRACE(loc.ToString());
    EXPECT_EQ(expected, brave::GetPanelContentsRoundedCorners(browser_view()));
    ExpectContentChildLayerCorners(side_panel, expected);
  };

  // Sidebar visible: the inner bottom corner uses the regular radius regardless
  // of alignment.
  const gfx::RoundedCornersF visible(0, 0, r, r);
  struct Case {
    bool right_aligned;
    gfx::RoundedCornersF hidden;  // inner bottom corner is the window corner.
  };
  const Case cases[] = {
      {true, gfx::RoundedCornersF(0, 0, rw, r)},   // right → lower-right.
      {false, gfx::RoundedCornersF(0, 0, r, rw)},  // left  → lower-left.
  };

  for (const auto& c : cases) {
    SCOPED_TRACE(c.right_aligned ? "right-aligned" : "left-aligned");
    prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, c.right_aligned);

    // Sidebar visible (kShowAlways): regular radius.
    service->SetSidebarShowOption(
        SidebarService::ShowSidebarOption::kShowAlways);
    ASSERT_TRUE(base::test::RunUntil(
        [&]() { return browser_view()->IsSidebarVisible(); }));
    expect_corners(visible);

    // Hide the sidebar UI: the callback must drive UpdateBorder() so the inner
    // bottom corner becomes the window-corner radius.
    service->SetSidebarShowOption(
        SidebarService::ShowSidebarOption::kShowNever);
    ASSERT_TRUE(base::test::RunUntil(
        [&]() { return !browser_view()->IsSidebarVisible(); }));
    expect_corners(c.hidden);

    // Show the sidebar UI again: back to the regular radius.
    service->SetSidebarShowOption(
        SidebarService::ShowSidebarOption::kShowAlways);
    ASSERT_TRUE(base::test::RunUntil(
        [&]() { return browser_view()->IsSidebarVisible(); }));
    expect_corners(visible);
  }
}

// Verify that the resize area is positioned correctly for both border states.
// In both cases the strip starts at the panel's outer edge with width
// kResizeStripWidth. Border state only affects z-order: without rounded
// corners the strip is reordered to the top so it wins the hit-test over
// the overlapping content edge.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest,
                       PanelResizeAreaPositionMatchesBorderState) {
  auto* panel_ui = SidePanelUI::From(browser());
  auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser());
  auto* side_panel = browser_view->side_panel();
  side_panel->DisableAnimationsForTesting();
  auto* prefs = browser()->GetProfile()->GetPrefs();

  // Growser-151: growser's default is the left; this test measures the
  // right-hand layout, so it sets it.
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, true);

  panel_ui->Toggle();
  ASSERT_TRUE(base::test::RunUntil([&]() { return side_panel->GetVisible(); }));

  auto* resize_area = side_panel->resize_area_for_testing();
  ASSERT_TRUE(resize_area);

  // Verifies resize strip position, width, z-order, and panel insets for the
  // given border mode. Panel is on the right in LTR, so the content-facing
  // edge is left and the outer edge is right.
  auto verify_state = [&](bool rounded_corners,
                          const base::Location& loc = FROM_HERE) {
    SCOPED_TRACE(loc.ToString());
    if (rounded_corners) {
      EXPECT_EQ(1, side_panel->GetInsets().left())
          << "rounded: 1px gap on the content-facing side, reserved for the "
             "outline (the content view otherwise owns its margin)";
      // The sidebar is visible here, so it sits between the panel and the
      // window edge and supplies the outer margin itself.
      ASSERT_TRUE(GetSidebarContainerView()->IsSidebarVisible());
      EXPECT_EQ(kRoundedCornersContentsOutlineThickness,
                side_panel->GetInsets().right())
          << "rounded, sidebar visible: outer-side gap is just the outline";
    } else {
      EXPECT_EQ(1, side_panel->GetInsets().left())
          << "plain: 1px separator on the content-facing side";
      EXPECT_EQ(0, side_panel->GetInsets().right())
          << "plain: no outer-side inset";
    }
    EXPECT_EQ(resize_area->GetBoundsInScreen().origin(),
              side_panel->GetBoundsInScreen().origin())
        << "resize strip should sit at the panel's outer edge";
    EXPECT_EQ(resize_area->width(),
              views::BraveSidePanelResizeArea::kResizeStripWidth)
        << "resize strip width should equal kResizeStripWidth";
    EXPECT_EQ(side_panel->GetIndexOf(resize_area),
              side_panel->children().size() - 1)
        << "resize strip should be the top-most child view";
  };

  prefs->SetBoolean(kWebViewRoundedCorners, true);
  RunScheduledLayouts();
  verify_state(true);

  prefs->SetBoolean(kWebViewRoundedCorners, false);
  RunScheduledLayouts();
  verify_state(false);

  // Switch to another panel that has brave panel header.
  panel_ui->Show(SidePanelEntryId::kBookmarks);
  ASSERT_TRUE(base::test::RunUntil([&]() {
    return panel_ui->IsSidePanelEntryShowing(
        SidePanelEntry::Key(SidePanelEntryId::kBookmarks));
  }));
  RunScheduledLayouts();
  verify_state(false);

  // Switch to another panel that doesn't have brave panel header.
  panel_ui->Show(SidePanelEntryId::kCustomizeChrome);
  ASSERT_TRUE(base::test::RunUntil([&]() {
    return panel_ui->IsSidePanelEntryShowing(
        SidePanelEntry::Key(SidePanelEntryId::kCustomizeChrome));
  }));
  RunScheduledLayouts();
  verify_state(false);
}

// Verify that the panel border insets follow the sidebar's horizontal
// alignment, in both LTR and RTL. Flipping kSidePanelHorizontalAlignment runs
// through BraveBrowserView::UpdateSideBarHorizontalAlignment(), and toggling
// kWebViewRoundedCorners runs through UpdateRoundedCornersUI(); both end up in
// SidePanel::UpdateBorder(). The content-facing edge owns the separator/margin
// and the outer edge owns the rounded-corner gap.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, PanelBorderInsetsFollowAlignment) {
  auto* panel_ui = SidePanelUI::From(browser());
  auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser());
  auto* side_panel = browser_view->side_panel();
  side_panel->DisableAnimationsForTesting();
  auto* prefs = browser()->GetProfile()->GetPrefs();

  panel_ui->Toggle();
  ASSERT_TRUE(base::test::RunUntil([&]() { return side_panel->GetVisible(); }));

  // Border insets live in the panel's stored (pre-mirror) coordinate space, so
  // they track the leading edge rather than the visual side: the web contents
  // sit on the panel's high-X (right) stored side when the sidebar is leading,
  // and on the low-X (left) side when it is trailing. browser_view
  // mirror-paints the panel in RTL, so the separator still renders against the
  // contents visually. This mirrors SidePanel::UpdateBorder()'s own
  // is_sidebar_leading = (IsRightAligned() == IsRTL()) logic.
  auto verify_state = [&](bool right_aligned, bool rounded_corners,
                          const base::Location& loc = FROM_HERE) {
    SCOPED_TRACE(loc.ToString());
    const bool is_sidebar_leading = (right_aligned == base::i18n::IsRTL());
    const gfx::Insets insets = side_panel->GetInsets();
    const int content_side =
        is_sidebar_leading ? insets.right() : insets.left();
    const int outer_side = is_sidebar_leading ? insets.left() : insets.right();
    if (rounded_corners) {
      EXPECT_EQ(1, content_side)
          << "rounded: 1px gap on the content-facing side, reserved for the "
             "outline (the content view otherwise owns its margin)";
      // The sidebar is visible here, so it sits between the panel and the
      // window edge and supplies the outer margin itself.
      ASSERT_TRUE(GetSidebarContainerView()->IsSidebarVisible());
      EXPECT_EQ(kRoundedCornersContentsOutlineThickness, outer_side)
          << "rounded, sidebar visible: outer-side gap is just the outline";
    } else {
      EXPECT_EQ(1, content_side)
          << "plain: 1px separator on the content-facing side";
      EXPECT_EQ(0, outer_side) << "plain: no outer-side inset";
    }
  };

  // Exercises every (alignment x rounded) combination, transitioning one pref
  // at a time so each step fires OnPreferenceChanged -> UpdateBorder(). Both
  // alignment directions (right->left and left->right) are covered. The matrix
  // ends at right-aligned + plain, so the first step of a second call (a
  // rounded change) is always a real change that recomputes the border.
  auto run_matrix = [&]() {
    prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, true);
    prefs->SetBoolean(kWebViewRoundedCorners, true);
    RunScheduledLayouts();
    ASSERT_TRUE(side_panel->IsRightAligned());
    verify_state(/*right_aligned=*/true, /*rounded_corners=*/true);

    prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, false);
    RunScheduledLayouts();
    ASSERT_FALSE(side_panel->IsRightAligned());
    verify_state(/*right_aligned=*/false, /*rounded_corners=*/true);

    prefs->SetBoolean(kWebViewRoundedCorners, false);
    RunScheduledLayouts();
    verify_state(/*right_aligned=*/false, /*rounded_corners=*/false);

    prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, true);
    RunScheduledLayouts();
    ASSERT_TRUE(side_panel->IsRightAligned());
    verify_state(/*right_aligned=*/true, /*rounded_corners=*/false);
  };

  // LTR.
  run_matrix();

  // RTL: the same stored-space expectations map to the mirror-image visual
  // sides. The first step inside the scope is a rounded-corners change, so the
  // border is recomputed with IsRTL() == true.
  {
    base::i18n::ScopedRTLForTesting scoped_rtl(/*rtl=*/true);
    run_matrix();
  }
}

// Regression test: the top container separator must remain visible when a
// side panel opens. Upstream's CalculateSeparatorInfo() would clear
// `top_container_separator` in this case, but
// BraveBrowserViewTabbedLayoutImpl::CalculateSeparatorInfo() promotes it back
// to true when rounded corners are off, so the separator stays shown.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest,
                       TopContainerSeparatorVisibleWhenPanelOpens) {
  browser()->GetProfile()->GetPrefs()->SetBoolean(kWebViewRoundedCorners,
                                                  false);
  RunScheduledLayouts();

  auto* brave_view =
      BraveBrowserView::From(BrowserView::GetBrowserViewForBrowser(browser()));
  auto* separator = brave_view->top_container_separator_for_testing();
  ASSERT_TRUE(separator);
  EXPECT_TRUE(separator->GetVisible());

  auto* panel_ui = SidePanelUI::From(browser());
  panel_ui->Show(SidePanelEntryId::kBookmarks);
  ASSERT_TRUE(
      base::test::RunUntil([&]() { return panel_ui->IsSidePanelShowing(); }));

  EXPECT_TRUE(separator->GetVisible());
}

class ScopedSidePanelUIForTesting {
 public:
  ScopedSidePanelUIForTesting(SidebarController* controller, SidePanelUI* ui)
      : controller_(controller) {
    controller_->SetSidePanelUIForTesting(ui);
  }
  ~ScopedSidePanelUIForTesting() {
    controller_->SetSidePanelUIForTesting(nullptr);
  }

 private:
  raw_ptr<SidebarController> controller_;
};

class MockSidePanelUI : public SidePanelUI {
 public:
  MOCK_METHOD(void,
              Show,
              (SidePanelEntryId, std::optional<SidePanelOpenTrigger>, bool),
              (override));
  MOCK_METHOD(void,
              Show,
              (SidePanelEntryKey, std::optional<SidePanelOpenTrigger>, bool),
              (override));
  MOCK_METHOD(void, ShowFrom, (SidePanelEntryKey, gfx::Rect), (override));
  MOCK_METHOD(void, Close, (SidePanelEntryHideReason, bool), (override));
  MOCK_METHOD(void,
              Toggle,
              (SidePanelEntryKey, SidePanelOpenTrigger),
              (override));
  MOCK_METHOD(std::optional<SidePanelEntryId>,
              GetCurrentEntryId,
              (),
              (const, override));
  MOCK_METHOD(int, GetCurrentEntryDefaultContentWidth, (), (const, override));
  MOCK_METHOD(void, OverrideContentsWidth, (int), (override));
  MOCK_METHOD(void, ResetContentsWidthOverride, (), (override));
  MOCK_METHOD(bool, IsSidePanelShowing, (), (const, override));
  MOCK_METHOD(bool,
              IsSidePanelEntryShowing,
              (const SidePanelEntryKey&),
              (const, override));
  MOCK_METHOD(bool,
              IsSidePanelEntryShowing,
              (const SidePanelEntry::Key&, bool),
              (const, override));
  MOCK_METHOD(base::CallbackListSubscription,
              RegisterSidePanelShown,
              (ShownCallback),
              (override));
  MOCK_METHOD(void,
              OnActiveTabChanged,
              (content::WebContents*, content::WebContents*, bool),
              (override));
  MOCK_METHOD(content::WebContents*,
              GetWebContentsForTest,
              (SidePanelEntryId),
              (override));
  MOCK_METHOD(void, DisableAnimationsForTesting, (), (override));
  MOCK_METHOD(void, SetNoDelaysForTesting, (bool), (override));
};

// Pressing a built-in panel item delegates to SidePanelUI::Toggle() with that
// item's entry key, so that opening, switching and closing are all decided by
// the side panel rather than mirrored sidebar state.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, PanelItemTogglesSidePanel) {
  MockSidePanelUI mock_ui;
  ScopedSidePanelUIForTesting scoped_ui(controller(), &mock_ui);

  const auto bookmarks_index =
      model()->GetIndexOf(SidebarItem::BuiltInItemType::kBookmarks);
  const auto reading_list_index =
      model()->GetIndexOf(SidebarItem::BuiltInItemType::kReadingList);
  ASSERT_TRUE(bookmarks_index.has_value());
  ASSERT_TRUE(reading_list_index.has_value());

  EXPECT_CALL(mock_ui, Toggle(SidePanelEntry::Key(SidePanelEntryId::kBookmarks),
                              SidePanelOpenTrigger::kToolbarButton));
  controller()->OnItemPressed(*bookmarks_index);
  testing::Mock::VerifyAndClearExpectations(&mock_ui);

  // Switching panels goes through Toggle() too; the side panel itself decides
  // whether that opens the new entry or closes the showing one.
  EXPECT_CALL(mock_ui,
              Toggle(SidePanelEntry::Key(SidePanelEntryId::kReadingList),
                     SidePanelOpenTrigger::kToolbarButton));
  controller()->OnItemPressed(*reading_list_index);
}

// Growser-gh88: Always/Never is a profile choice; a hover reveal belongs to the
// current window.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, ToolbarButtonControlsSidebar) {
  using ShowSidebarOption = SidebarService::ShowSidebarOption;
  auto* profile = browser()->GetProfile();
  auto* service = SidebarServiceFactory::GetForProfile(profile);
  auto* sidebar_container = GetSidebarContainerView();
  auto* button = GetSidePanelToolbarButton();
  ASSERT_TRUE(button);
  // Growser-gh88
  ASSERT_TRUE(button->GetVisible());
  ASSERT_TRUE(sidebar_container->IsSidebarVisible());
  ASSERT_EQ(ShowSidebarOption::kShowAlways, service->GetSidebarShowOption());

  button->button_controller()->NotifyClick();
  EXPECT_EQ(ShowSidebarOption::kShowNever, service->GetSidebarShowOption());
  EXPECT_FALSE(sidebar_container->IsSidebarVisible());
  ASSERT_TRUE(button->GetVisible());
  EXPECT_FALSE(controller()->sidebar_pinned());

  // Growser-gh88
  button->button_controller()->NotifyClick();
  EXPECT_EQ(ShowSidebarOption::kShowAlways, service->GetSidebarShowOption());
  EXPECT_TRUE(sidebar_container->IsSidebarVisible());
  EXPECT_TRUE(button->GetVisible());
  EXPECT_FALSE(controller()->sidebar_pinned());

  // A toolbar reveal should dismiss on the usual hover timer when the
  // cursor stays outside the sidebar.
  auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser());
  ui::test::EventGenerator event_generator(
      views::GetRootWindow(browser_view->GetWidget()),
      browser_view->GetNativeWindow());
  event_generator.MoveMouseTo(
      browser_view->toolbar()->GetBoundsInScreen().CenterPoint());
  // Growser-gh88
  ASSERT_FALSE(sidebar_container->IsMouseHovered());
  service->SetSidebarShowOption(ShowSidebarOption::kShowOnMouseOver);
  ASSERT_FALSE(sidebar_container->IsSidebarVisible());
  ASSERT_TRUE(button->GetVisible());

  button->button_controller()->NotifyClick();
  // Growser-gh88
  EXPECT_TRUE(sidebar_container->IsSidebarVisible());
  EXPECT_FALSE(controller()->sidebar_pinned());
  EXPECT_EQ(ShowSidebarOption::kShowOnMouseOver,
            service->GetSidebarShowOption());
  EXPECT_TRUE(base::test::RunUntil(
      [&]() { return !sidebar_container->IsSidebarVisible(); }));
  EXPECT_EQ(ShowSidebarOption::kShowOnMouseOver,
            service->GetSidebarShowOption());

  // Growser-gh88
  profile->GetPrefs()->SetBoolean(kShowSidePanelButton, false);
  EXPECT_FALSE(button->GetVisible());
  service->SetSidebarShowOption(ShowSidebarOption::kShowAlways);
  EXPECT_FALSE(button->GetVisible());
}

// Growser-gh88: the sidebar setting never applies a persistent button highlight.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest,
                       // Growser-gh88
                       ToolbarButtonHasNoPersistentHighlight) {
  using ShowOption = SidebarService::ShowSidebarOption;
  auto* service = SidebarServiceFactory::GetForProfile(browser()->GetProfile());
  auto* button = GetSidePanelToolbarButton();
  ASSERT_TRUE(button);
  ASSERT_TRUE(button->GetVisible());
  // Growser-gh88
  auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser());
  ui::test::EventGenerator event_generator(
      views::GetRootWindow(browser_view->GetWidget()),
      browser_view->GetNativeWindow());
  event_generator.MoveMouseTo(
      browser_view->toolbar()->GetBoundsInScreen().CenterPoint());
  ASSERT_FALSE(button->IsMouseHovered());

  // Growser-gh88
  for (auto next : {ShowOption::kShowNever, ShowOption::kShowAlways}) {
    button->button_controller()->NotifyClick();
    ASSERT_EQ(next, service->GetSidebarShowOption());
    base::RunLoop().RunUntilIdle();
    EXPECT_FALSE(views::InkDrop::Get(button)->GetHighlighted());
  }
}

// Exercises the side panel's own rounded outline (SidePanel::UpdateBorder(),
// via the panel's border -- there's no separate overlay view anymore):
//   * with rounded corners off, the border is a plain 1px separator, no extra
//     top/inner gap is reserved, and
//   * with rounded corners on, the border reserves a slim 1px gap on the
//     top/inner edges (where the header/content would otherwise be flush with
//     the panel edge) so the outline has room to show on all four sides, and
//     the outer edge reserves either the slim gap or the wider window margin
//     depending on whether the sidebar is between the panel and the window
//     edge (see brave::GetPanelOuterEdgeMargin()).
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, PanelRoundedOutline) {
  auto* panel_ui = SidePanelUI::From(browser());
  auto* side_panel = browser_view()->side_panel();
  side_panel->DisableAnimationsForTesting();
  auto* prefs = browser()->GetProfile()->GetPrefs();
  auto* service = SidebarServiceFactory::GetForProfile(browser()->GetProfile());

  // Growser-151: the insets below name a content-facing (left) and an outer
  // (right) edge, which is the right-hand layout. Growser starts the sidebar
  // on the left, where those two swap, so the layout under test is set here.
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, true);

  // Open the panel with rounded corners off: a plain separator, no top gap.
  prefs->SetBoolean(kWebViewRoundedCorners, false);
  panel_ui->Toggle();
  ASSERT_TRUE(base::test::RunUntil([&]() { return side_panel->GetVisible(); }));
  RunScheduledLayouts();

  // If panel has header, top insets includeis header height.
  int header_height = 0;
  if (auto* header = side_panel->GetHeaderView<BraveSidePanelHeader>()) {
    header_height = header->height();
  }
  EXPECT_EQ(0, side_panel->GetInsets().top() - header_height)

      << "no rounded corners: no top gap reserved for an outline";

  // Turn rounded corners on: the border reserves a 1px gap on the top and
  // content-facing (inner) edges. The sidebar is visible here, so it sits
  // between the panel and the window edge and supplies the outer gap itself
  // through its buttons' padding -- the panel only needs the outline there.
  prefs->SetBoolean(kWebViewRoundedCorners, true);
  RunScheduledLayouts();
  ASSERT_TRUE(GetSidebarContainerView()->IsSidebarVisible());
  {
    const gfx::Insets insets = side_panel->GetInsets();
    constexpr int kOutlineThickness = 1;
    EXPECT_EQ(kOutlineThickness, insets.top() - header_height)
        << "rounded corners: 1px top gap reserved for the outline";
    EXPECT_EQ(kOutlineThickness, insets.left())
        << "rounded corners: 1px content-facing gap reserved for the outline";
    EXPECT_EQ(kRoundedCornersContentsOutlineThickness, insets.right())
        << "sidebar visible: outer-side gap is just the outline, since the "
           "sidebar supplies the margin";
  }

  // Hide the sidebar: the panel's outer edge now faces the window chrome
  // directly, so it reserves the full margin to align with the main content.
  service->SetSidebarShowOption(SidebarService::ShowSidebarOption::kShowNever);
  ASSERT_TRUE(base::test::RunUntil(
      [&]() { return !GetSidebarContainerView()->IsSidebarVisible(); }));
  RunScheduledLayouts();
  EXPECT_EQ(kRoundedCornersContentsViewMargin +
                kRoundedCornersContentsOutlineThickness,
            side_panel->GetInsets().right())
      << "sidebar hidden: outer-side gap matches main content (margin + "
         "outline thickness)";

  // Disabling rounded corners drops the extra top/inner gap again.
  prefs->SetBoolean(kWebViewRoundedCorners, false);
  RunScheduledLayouts();
  EXPECT_EQ(0, side_panel->GetInsets().top() - header_height)
      << "no rounded corners: no top gap reserved for an outline";
}

IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, SidebarItemHighlightState) {  // Growser-gh88
  auto* panel_ui = SidePanelUI::From(browser());
  auto* side_panel = browser_view()->side_panel();
  auto* service = SidebarServiceFactory::GetForProfile(browser()->GetProfile());
  auto items_contents_view = GetSidebarItemsContentsView(controller());
  SidebarContainerView* sidebar = GetSidebarContainerView();

  side_panel->DisableAnimationsForTesting();

  // Start with sidebar hidden so we can drive visibility entirely through
  // ToggleSidebarPinning below.
  service->SetSidebarShowOption(SidebarService::ShowSidebarOption::kShowNever);
  ASSERT_TRUE(
      base::test::RunUntil([&]() { return !sidebar->IsSidebarVisible(); }));

  // Open a panel to establish an active sidebar item whose ink drop we can
  // inspect. The sidebar must still be hidden afterwards (kShowNever).
  panel_ui->Toggle();
  ASSERT_TRUE(
      base::test::RunUntil([&]() { return panel_ui->IsSidePanelShowing(); }));
  RunScheduledLayouts();
  EXPECT_FALSE(sidebar->IsSidebarVisible());
  const auto active_index = model()->active_index();
  EXPECT_TRUE(active_index);

  // Show the sidebar and verify the active item's ink drop is highlighted.
  // This was broken: ShowSidebar() didn't re-sync item state, and
  // SetActiveState() short-circuited when active_ hadn't changed, so the ink
  // drop remained HIDDEN even though the item was active.
  controller()->ToggleSidebarPinning();
  EXPECT_TRUE(sidebar->IsSidebarVisible());
  auto* active_item_view = views::AsViewClass<SidebarItemView>(
      items_contents_view->children()[*active_index].get());
  ASSERT_TRUE(active_item_view);
  auto* ink_drop = views::InkDrop::Get(active_item_view)->GetInkDrop();
  EXPECT_EQ(views::InkDropState::ACTIVATED, ink_drop->GetTargetInkDropState());

  // Hide and re-show to confirm the fix holds across multiple toggle cycles.
  controller()->ToggleSidebarPinning();
  EXPECT_FALSE(sidebar->IsSidebarVisible());
  EXPECT_EQ(views::InkDropState::HIDDEN, ink_drop->GetTargetInkDropState());

  controller()->ToggleSidebarPinning();
  EXPECT_TRUE(sidebar->IsSidebarVisible());
  EXPECT_EQ(views::InkDropState::ACTIVATED, ink_drop->GetTargetInkDropState());
}

// The control view clips to its layer bounds (see
// SidebarContainerView::AddChildViews), so it must never be laid out narrower
// than its children or the overhang is silently cut off. Its width is the
// button width in every rounded-corners / alignment combination, and no border
// is installed: the gap toward the contents is supplied by the buttons' own
// horizontal padding plus a zeroed contents margin on the sidebar side.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest,
                       ControlViewWidthIgnoresRoundedCorners) {
  auto* prefs = browser()->GetProfile()->GetPrefs();
  auto* control_view = GetSidebarControlView();
  const int button_width =
      SidebarButtonView::kSidebarButtonSize + SidebarButtonView::kMargin * 2;

  // Growser-151: growser's default is the left; the insets under test belong
  // to the right-hand layout, so it is set here.
  prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, true);
  RunScheduledLayouts();
  ASSERT_FALSE(IsSidebarUIOnLeft());

  for (const bool rounded_corners : {false, true}) {
    for (const bool on_left : {false, true}) {
      SCOPED_TRACE(absl::StrFormat("rounded_corners=%d on_left=%d",
                                   rounded_corners, on_left));

      prefs->SetBoolean(kWebViewRoundedCorners, rounded_corners);
      prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, !on_left);
      RunScheduledLayouts();
      ASSERT_EQ(on_left, IsSidebarUIOnLeft());

      EXPECT_FALSE(control_view->GetBorder())
          << "no border should be installed on the control view";
      EXPECT_EQ(button_width, control_view->GetPreferredSize().width())
          << "control view must stay as wide as its buttons";
    }
  }
}

// Regression test for https://github.com/brave/brave-browser/issues/59817: the
// focus ring around sidebar items was cut off when the vertical tab strip was
// on the same side as the sidebar, because the strip's host view was sized 3px
// narrower than the strip itself and the strip painted the difference over the
// sidebar's edge. Covers both halves of that:
//   * the strip and the sidebar must not overlap, and
//   * every button must stay inside the layers that clip it
//     (SidebarControlView and SidebarItemsScrollView both mask to bounds), so
//     the focus ring it paints stays whole.
// Swept over every sidebar/strip side combination, since only the same-side
// ones put chrome on both of the sidebar's edges at once.
//
// Only the horizontal extent is checked: the items contents view is
// deliberately offset vertically when scrolled, so vertical overflow is by
// design.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, SidebarButtonsStayWithinClipBounds) {
  auto* prefs = browser()->GetProfile()->GetPrefs();
  prefs->SetBoolean(kWebViewRoundedCorners, true);

  brave::ToggleVerticalTabStrip(browser());
  ASSERT_TRUE(
      VerticalTabController::From(browser())->ShouldShowBraveVerticalTabs());

  auto* control_view = GetSidebarControlView();
  auto* scroll_view = GetSidebarItemsScrollView(controller());
  auto items_contents_view = GetSidebarItemsContentsView(controller());

  // Reports the full geometry on failure: knowing which view is too narrow and
  // by how much is what pins down a clip like this.
  auto expect_horizontally_inside = [](views::View* child, views::View* clipper,
                                       std::string_view what) {
    gfx::RectF rect(child->GetLocalBounds());
    views::View::ConvertRectToTarget(child, clipper, &rect);
    const gfx::Rect bounds = gfx::ToEnclosingRect(rect);
    const gfx::Rect clip = clipper->GetLocalBounds();
    const std::string detail = absl::StrFormat(
        "%s: bounds=%s in clip=%s (child %s pref=%s, clipper %s pref=%s)", what,
        bounds.ToString(), clip.ToString(), child->GetClassName(),
        child->GetPreferredSize().ToString(), clipper->GetClassName(),
        clipper->GetPreferredSize().ToString());
    // Host containment is the proxy for the focus ring fitting. The ring's own
    // view bounds are deliberately the host outset by
    // `halo_thickness + kFocusRingOutset`, so they always exceed the host and
    // are not a useful thing to assert; what it paints is the highlight path
    // (inset by SidebarButtonView::kMargin) outset by the same budget, which
    // lands exactly on the host bounds. So a host that fits has a ring that
    // fits -- with zero slack, hence the static_assert on kMargin.
    EXPECT_GE(bounds.x(), clip.x()) << "overhangs on the left -- " << detail;
    EXPECT_LE(bounds.right(), clip.right())
        << "overhangs on the right -- " << detail;
  };

  for (const bool sidebar_on_left : {false, true}) {
    for (const bool vtab_on_right : {false, true}) {
      SCOPED_TRACE(absl::StrFormat("sidebar_on_left=%d vtab_on_right=%d",
                                   sidebar_on_left, vtab_on_right));

      prefs->SetBoolean(prefs::kSidePanelHorizontalAlignment, !sidebar_on_left);
      prefs->SetBoolean(brave_tabs::kVerticalTabsOnRight, vtab_on_right);
      RunScheduledLayouts();
      ASSERT_EQ(sidebar_on_left, IsSidebarUIOnLeft());
      ASSERT_TRUE(GetSidebarContainerView()->IsSidebarVisible());

      SCOPED_TRACE(absl::StrFormat(
          "container=%s control=%s scroll=%s items_contents=%s",
          GetSidebarContainerView()->bounds().ToString(),
          control_view->bounds().ToString(), scroll_view->bounds().ToString(),
          items_contents_view->bounds().ToString()));

      for (views::View* child : control_view->children()) {
        if (child->GetVisible()) {
          expect_horizontally_inside(child, control_view, "control view child");
        }
      }

      ASSERT_FALSE(items_contents_view->children().empty());
      for (views::View* item : items_contents_view->children()) {
        if (item->GetVisible()) {
          expect_horizontally_inside(item, scroll_view, "sidebar item");
        }
      }

      // The sidebar and the vertical tab strip must abut, not overlap. An
      // overlap lets the strip paint over the sidebar's edge, covering its
      // focus ring -- indistinguishable from a clip on screen, and the actual
      // cause of #59817. Screen coordinates sidestep the stored-vs-mirrored
      // distinction.
      //
      // Check the strip *container*, not the host: the container sizes itself
      // from the region view's preferred width while the sidebar is positioned
      // against the host's, so only the container reveals the overflow.
      const gfx::Rect sidebar_screen =
          GetSidebarContainerView()->GetBoundsInScreen();
      const gfx::Rect vtab_host_screen =
          GetVerticalTabsContainer()->GetBoundsInScreen();
      const gfx::Rect vtab_strip_screen =
          browser_view()
              ->vertical_tab_strip_container_view()
              ->GetBoundsInScreen();
      EXPECT_FALSE(sidebar_screen.Intersects(vtab_host_screen))
          << "sidebar " << sidebar_screen.ToString()
          << " overlaps vertical tab host " << vtab_host_screen.ToString();
      EXPECT_FALSE(sidebar_screen.Intersects(vtab_strip_screen))
          << "sidebar " << sidebar_screen.ToString()
          << " overlaps vertical tab strip " << vtab_strip_screen.ToString()
          << " (host " << vtab_host_screen.ToString() << ")";
    }
  }
}

class SidebarBrowserTestWithFocusMode : public SidebarBrowserTest {
 public:
  SidebarBrowserTestWithFocusMode() {
    feature_list_.InitAndEnableFeature(::features::kBraveFocusMode);
  }
  ~SidebarBrowserTestWithFocusMode() override = default;

  FocusModeController* focus_mode_controller() {
    return FocusModeController::From(browser());
  }

  void SetSidebarShowOption(SidebarService::ShowSidebarOption option) {
    SidebarServiceFactory::GetForProfile(browser()->GetProfile())
        ->SetSidebarShowOption(option);
  }

  // Moves the cursor into the sidebar's hot corner and dispatches a mouse move,
  // mirroring the mechanism used by ShowSidebarOnMouseOverTest.
  void MoveMouseToSidebarHotCorner() {
    browser_view()->DeprecatedLayoutImmediately();
    browser()->GetProfile()->GetPrefs()->SetBoolean(
        prefs::kSidePanelHorizontalAlignment, false);

    gfx::Point hot_corner =
        browser_view()->GetBoundingBoxInScreenForMouseOverHandling().origin();
    hot_corner.Offset(2, 2);
    display::Screen::Get()->SetCursorScreenPointForTesting(hot_corner);
    HandleBrowserWindowMouseEvent();
  }

 private:
  base::test::ScopedFeatureList feature_list_;
  display::test::TestScreen screen_{/*create_display=*/true,
                                    /*register_screen=*/true};
};

// While Focus Mode is active, an always-shown sidebar switches to hover-driven
// auto-hide, then returns to always-shown when Focus Mode is disabled.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWithFocusMode,
                       AlwaysShownSidebarAutoHidesInFocusMode) {
  SetSidebarShowOption(SidebarService::ShowSidebarOption::kShowAlways);

  auto* sidebar_container = GetSidebarContainerView();
  ASSERT_TRUE(focus_mode_controller());
  ASSERT_TRUE(sidebar_container->IsSidebarVisible());

  // Enabling Focus Mode auto-hides the always-shown sidebar.
  focus_mode_controller()->SetEnabled(true);
  EXPECT_FALSE(sidebar_container->IsSidebarVisible());

  // The sidebar is now hover-driven: moving into the hot corner reveals it.
  MoveMouseToSidebarHotCorner();
  EXPECT_TRUE(sidebar_container->IsSidebarVisible());

  // Disabling Focus Mode restores the always-shown behavior.
  focus_mode_controller()->SetEnabled(false);
  EXPECT_TRUE(sidebar_container->IsSidebarVisible());
}

// Focus Mode must not reveal a sidebar the user has chosen to never show.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTestWithFocusMode,
                       NeverShownSidebarStaysHiddenInFocusMode) {  // Growser-gh88
  SetSidebarShowOption(SidebarService::ShowSidebarOption::kShowNever);

  auto* sidebar_container = GetSidebarContainerView();
  ASSERT_FALSE(sidebar_container->IsSidebarVisible());

  focus_mode_controller()->SetEnabled(true);
  EXPECT_FALSE(sidebar_container->IsSidebarVisible());

  focus_mode_controller()->SetEnabled(false);
  EXPECT_FALSE(sidebar_container->IsSidebarVisible());
}

// Growser-140
// Pinned tabs in the sidebar (growser#140). The rule these tests hold the
// feature to is that a pinned tab is drawn exactly once: what the sidebar
// hosts leaves the tab strip. Growser-gh77: the sidebar hosts every pin, and
// scrolls them when they do not fit.
class SidebarPinnedTabsBrowserTest : public SidebarBrowserTest {
 public:
  SidebarPinnedTabsBrowserTest() = default;
  ~SidebarPinnedTabsBrowserTest() override = default;

 protected:
  static constexpr int kPinnedTabCount = 3;

  void SetUpOnMainThread() override {
    SidebarBrowserTest::SetUpOnMainThread();

    SidebarServiceFactory::GetForProfile(browser()->GetProfile())
        ->SetSidebarShowOption(SidebarService::ShowSidebarOption::kShowAlways);

    for (int i = 0; i < kPinnedTabCount; i++) {
      chrome::AddTabAt(browser(), GURL(url::kAboutBlankURL), -1, false);
      tab_model()->SetTabPinned(i, true);
    }
    ASSERT_EQ(kPinnedTabCount, tab_model()->IndexOfFirstNonPinnedTab());
  }

  void SetShowPinnedTabs(bool enabled) {
    browser()->GetProfile()->GetPrefs()->SetBoolean(kSidebarShowPinnedTabs,
                                                    enabled);
    RunLayout();
  }

  void RunLayout() {
    views::test::RunScheduledLayout(browser_view());
    browser_view()->DeprecatedLayoutImmediately();
  }

  int HostedBySidebar() const {
    return GetSidebarPinnedTabsView()->hosted_count();
  }

  // Pinned tabs the strip is actually drawing.
  int DrawnByTabStrip() {
    auto* tab_strip = browser_view()->horizontal_tab_strip_for_testing();
    int drawn = 0;
    for (int i = 0; i < tab_model()->IndexOfFirstNonPinnedTab(); i++) {
      if (tab_strip->tab_at(i)->GetVisible()) {
        drawn++;
      }
    }
    return drawn;
  }

  // The invariant the whole feature rests on: every pinned tab is on exactly
  // one of the two surfaces. Counted from the model rather than from
  // kPinnedTabCount, because a test that needs scrolling pins more (see
  // PinTabsUntilTheyScroll).
  void ExpectNoTabLostOrDoubled() {
    EXPECT_EQ(tab_model()->IndexOfFirstNonPinnedTab(),
              HostedBySidebar() + DrawnByTabStrip());
  }

  // Growser-gh77: the scroll view the pinned block lives in.
  views::ScrollView* PinnedTabsScrollView() {
    return views::ScrollView::GetScrollViewForContents(
        GetSidebarPinnedTabsView());
  }

  // Growser-gh77: whether the pinned block is taller than what shows of it.
  bool PinnedTabsScroll() {
    return GetSidebarPinnedTabsView()->height() >
           PinnedTabsScrollView()->height();
  }

  // Growser-145, Growser-gh77: pin tabs until the pinned block has to scroll,
  // and answer how many are pinned in the end. Every step must still host
  // them all.
  //
  // Shrinking the window is not enough to run out of room everywhere. The
  // minimum window height is the platform's, not ours: macOS refuses to go
  // below 405px, and at that height the sidebar is still 324px tall and holds
  // all three of the fixture's pinned tabs comfortably (measured). Adding
  // entries works on any window that exists.
  int PinTabsUntilTheyScroll() {
    for (int i = 0; i < 40; i++) {
      if (PinnedTabsScroll()) {
        return tab_model()->IndexOfFirstNonPinnedTab();
      }
      chrome::AddTabAt(browser(), GURL(url::kAboutBlankURL), -1, false);
      tab_model()->SetTabPinned(tab_model()->count() - 1, true);
      RunLayout();
      EXPECT_EQ(tab_model()->IndexOfFirstNonPinnedTab(), HostedBySidebar());
      ExpectNoTabLostOrDoubled();
    }
    ADD_FAILURE() << "40 pinned tabs and the pinned block still fits";
    return tab_model()->IndexOfFirstNonPinnedTab();
  }

  // Growser-165
  views::View* EntryAt(int index) {
    return GetSidebarPinnedTabsView()->children()[index];
  }

  // The gesture is driven at the view layer rather than with
  // ui::test::EventGenerator, and that is deliberate. Measured in this suite:
  // a generated left button never reaches this widget at all - after
  // MoveMouseTo the entry does not even go to STATE_HOVERED - while a right
  // click through the same generator does arrive and opens a menu.
  // Growser-gh61: rather than test the harness, these drive the
  // handlers directly and assert separately, with EventHandlerAt(), that a
  // real click at that point would be delivered to the entry.
  // Growser-gh92
  ui::MouseEvent MouseEventAt(ui::EventType type,
                              const gfx::Point& p,
                              int modifiers = 0) {
    return ui::MouseEvent(type, p, p, ui::EventTimeForNow(),
                          // Growser-gh92
                          ui::EF_LEFT_MOUSE_BUTTON | modifiers,
                          ui::EF_LEFT_MOUSE_BUTTON);
  }

  void OptionClick(views::View* view) {
    ASSERT_TRUE(view);
    const gfx::Point center = view->GetLocalBounds().CenterPoint();
    ASSERT_TRUE(view->OnMousePressed(
        MouseEventAt(ui::EventType::kMousePressed, center, ui::EF_ALT_DOWN)));
    view->OnMouseReleased(
        MouseEventAt(ui::EventType::kMouseReleased, center, ui::EF_ALT_DOWN));
    base::RunLoop().RunUntilIdle();
    RunLayout();
  }

  void ExpectSplitOrder(content::WebContents* left,
                        content::WebContents* right) {
    auto* split_view = GetBraveMultiContentsView();
    ASSERT_TRUE(split_view->IsInSplitView());
    auto* left_pane = split_view->GetContentsContainerViewFor(left);
    auto* right_pane = split_view->GetContentsContainerViewFor(right);
    ASSERT_TRUE(left_pane);
    ASSERT_TRUE(right_pane);
    EXPECT_TRUE(left_pane->GetVisible());
    EXPECT_TRUE(right_pane->GetVisible());
    EXPECT_LT(left_pane->bounds().CenterPoint().x(),
              right_pane->bounds().CenterPoint().x());
  }

  views::LabelButton* GetSplitToolbarButton() {
    return views::AsViewClass<views::LabelButton>(
        browser_view()->toolbar()->GetViewByElementId(
            kToolbarSplitTabsToolbarButtonElementId));
  }

  void SelectSplitToolbarMenuItem(views::LabelButton* button, size_t index) {
    ASSERT_TRUE(button->GetVisible());
    ASSERT_TRUE(button->OnKeyPressed(
        ui::KeyEvent(ui::EventType::kKeyPressed, ui::VKEY_SPACE, ui::EF_NONE)));
    auto* widget = button->GetWidget();
    auto* menu = views::MenuController::GetForOwnerWidget(widget);
    ASSERT_TRUE(menu);
    auto* selected_item = menu->GetSelectedMenuItem();
    ASSERT_TRUE(selected_item);
    auto* submenu = selected_item->GetRootMenuItem()->GetSubmenu();
    ASSERT_EQ(2u, submenu->GetMenuItems().size());
    menu->SelectItemAndOpenSubmenu(submenu->GetMenuItemAt(index));
    ui::KeyEvent accept(ui::EventType::kKeyPressed, ui::VKEY_RETURN,
                        ui::EF_NONE);
    menu->OnWillDispatchKeyEvent(&accept);
    ASSERT_TRUE(base::test::RunUntil(
        [&] { return !views::MenuController::GetForOwnerWidget(widget); }));
    RunLayout();
  }

  void ExpectRegularTabSplit(bool click_left_tab) {
    const int first = tab_model()->IndexOfFirstNonPinnedTab();
    ASSERT_TRUE(tab_model()->ContainsIndex(first));
    for (int i = 0; i < 2; ++i) {
      chrome::AddTabAt(browser(), GURL(url::kAboutBlankURL), -1, false);
    }
    const int last = tab_model()->count() - 1;
    auto* left = tab_model()->GetWebContentsAt(first);
    auto* right = tab_model()->GetWebContentsAt(last);
    tab_model()->ActivateTabAt(click_left_tab ? last : first);
    RunLayout();
    auto* strip = browser_view()->horizontal_tab_strip_for_testing();

    // Option-clicking the current tab leaves it as the sole visible page.
    const int active_index = tab_model()->active_index();
    OptionClick(strip->tab_at(active_index));
    ASSERT_FALSE(GetBraveMultiContentsView()->IsInSplitView());
    EXPECT_EQ(active_index, tab_model()->active_index());

    OptionClick(strip->tab_at(click_left_tab ? first : last));
    EXPECT_EQ(last + 1, tab_model()->count());
    ExpectSplitOrder(left, right);
    auto* split_button = GetSplitToolbarButton();
    ASSERT_TRUE(split_button);
    EXPECT_TRUE(split_button->GetVisible());
    EXPECT_EQ(gfx::Size(16, 16),
              split_button->GetImage(views::Button::STATE_NORMAL).size());
  }

  void ExpectClosingSplitPinDiscardsOnlyIt(bool close_from_mini_toolbar,
                                           bool pinned_partner,
                                           bool preselect_pair = false) {
    SetShowPinnedTabs(true);
    const int hosted_count = HostedBySidebar();
    ASSERT_GE(hosted_count, pinned_partner ? 2 : 1);
    ASSERT_TRUE(embedded_test_server()->Start());

    const int target_index = close_from_mini_toolbar || !pinned_partner ? 0 : 1;
    int partner_index = 1 - target_index;
    if (!pinned_partner) {
      const int first_regular_index = tab_model()->IndexOfFirstNonPinnedTab();
      ASSERT_TRUE(tab_model()->ContainsIndex(first_regular_index));
      chrome::AddTabAt(browser(), GURL(url::kAboutBlankURL), -1, false);
      partner_index = tab_model()->count() - 1;
      ASSERT_GT(partner_index, first_regular_index);
    }
    const auto target = tab_model()->GetTabAtIndex(target_index)->GetHandle();
    const auto partner = tab_model()->GetTabAtIndex(partner_index)->GetHandle();
    auto* target_contents = target.Get()->GetContents();
    auto* partner_contents = partner.Get()->GetContents();
    const auto target_home = embedded_test_server()->GetURL("/title1.html");
    const auto partner_home = embedded_test_server()->GetURL("/title2.html");
    ASSERT_TRUE(content::NavigateToURL(target_contents, target_home));
    ASSERT_TRUE(content::NavigateToURL(partner_contents, partner_home));
    SetPinnedTabHomeURL(target_contents, target_home);
    if (pinned_partner) {
      SetPinnedTabHomeURL(partner_contents, partner_home);
    }
    ASSERT_TRUE(content::ExecJs(partner_contents, "window.partnerState = 42"));

    const int active_index =
        close_from_mini_toolbar ? partner_index : target_index;
    const int clicked_index =
        close_from_mini_toolbar ? target_index : partner_index;
    tab_model()->ActivateTabAt(active_index);
    if (preselect_pair) {
      auto selection = tab_model()->selection_model();
      selection.AddTabToSelection(partner.Get());
      tab_model()->SetSelectionFromModel(std::move(selection));
    }
    RunLayout();
    const int tab_count = tab_model()->count();
    if (pinned_partner || close_from_mini_toolbar) {
      OptionClick(EntryAt(clicked_index));
    } else {
      auto* strip = browser_view()->horizontal_tab_strip_for_testing();
      OptionClick(strip->tab_at(clicked_index));
    }
    EXPECT_FALSE(target.Get()->IsSplit());
    EXPECT_FALSE(partner.Get()->IsSplit());
    if (target_index < partner_index) {
      ExpectSplitOrder(target_contents, partner_contents);
    } else {
      ExpectSplitOrder(partner_contents, target_contents);
    }

    if (close_from_mini_toolbar) {
      ASSERT_EQ(partner.Get(), tab_model()->GetActiveTab());
      auto* target_pane =
          GetBraveMultiContentsView()->GetContentsContainerViewFor(
              target_contents);
      ASSERT_TRUE(target_pane);
      auto* mini_toolbar = target_pane->mini_toolbar();
      ASSERT_TRUE(mini_toolbar->GetVisible());
      auto* close_button = mini_toolbar->close_button_for_testing();
      ASSERT_TRUE(close_button->GetVisible());
      const auto center = close_button->GetLocalBounds().CenterPoint();
      ASSERT_TRUE(close_button->OnMousePressed(
          MouseEventAt(ui::EventType::kMousePressed, center)));
      close_button->OnMouseReleased(
          MouseEventAt(ui::EventType::kMouseReleased, center));
    } else {
      ASSERT_EQ(target.Get(), tab_model()->GetActiveTab());
      if (preselect_pair) {
        ASSERT_EQ(2u, tab_model()->selection_model().selected_tabs().size());
        ASSERT_TRUE(target.Get()->IsSelected());
        ASSERT_TRUE(partner.Get()->IsSelected());
      }
      chrome::CloseTab(browser());
    }

    ASSERT_TRUE(base::test::RunUntil([&] {
      auto* closed_tab = target.Get();
      return !closed_tab || closed_tab->GetContents()->WasDiscarded();
    }));
    ASSERT_TRUE(target.Get());
    ASSERT_TRUE(partner.Get());
    EXPECT_EQ(tab_count, tab_model()->count());
    EXPECT_EQ(hosted_count, HostedBySidebar());
    EXPECT_TRUE(target.Get()->IsPinned());
    EXPECT_EQ(pinned_partner, partner.Get()->IsPinned());
    EXPECT_FALSE(target.Get()->GetSplit().has_value());
    EXPECT_FALSE(partner.Get()->GetSplit().has_value());
    EXPECT_FALSE(GetBraveMultiContentsView()->IsInSplitView());
    if (base::FeatureList::IsEnabled(::features::kWebContentsDiscard)) {
      EXPECT_EQ(target_contents, target.Get()->GetContents());
    }
    EXPECT_EQ(partner.Get(), tab_model()->GetActiveTab());
    ASSERT_EQ(partner_contents, partner.Get()->GetContents());
    EXPECT_FALSE(partner_contents->WasDiscarded());
    EXPECT_EQ(42, content::EvalJs(partner_contents, "window.partnerState"));
  }

  // Presses on the entry at |from| and drags through |waypoints| (given in the
  // block's coordinates), releasing at the last one. |recognised| reports
  // whether the block ever saw the gesture become a drag, so a caller can tell
  // "never recognised" from "recognised and dropped nowhere" - the model alone
  // says the same thing for both.
  void DragEntryThrough(int from,
                        const std::vector<gfx::Point>& waypoints,
                        bool* recognised = nullptr) {
    views::View* entry = EntryAt(from);
    entry->OnMousePressed(MouseEventAt(ui::EventType::kMousePressed,
                                       entry->GetLocalBounds().CenterPoint()));

    gfx::Point last;
    for (const gfx::Point& waypoint : waypoints) {
      last = waypoint;
      views::View::ConvertPointToTarget(GetSidebarPinnedTabsView(), entry,
                                        &last);
      entry->OnMouseDragged(MouseEventAt(ui::EventType::kMouseDragged, last));
    }
    if (recognised) {
      *recognised = GetSidebarPinnedTabsView()->IsDraggingForTesting();
    }
    entry->OnMouseReleased(MouseEventAt(ui::EventType::kMouseReleased, last));
    RunLayout();
  }

  void DragEntryTo(int from,
                   const gfx::Point& to,
                   bool* recognised = nullptr) {
    DragEntryThrough(from, {to}, recognised);
  }

  // The gap above the entry at |index|, in the block's coordinates - where a
  // drop puts the dragged tab.
  gfx::Point GapAbove(int index) {
    const gfx::Rect bounds = EntryAt(index)->bounds();
    return gfx::Point(bounds.CenterPoint().x(), bounds.y() + 1);
  }

  // Which view a click at |point_in_screen| would actually be delivered to.
  // A test that presses somewhere and asserts on the result cannot tell "the
  // handler ignored it" from "something else was on top", and those need
  // different fixes.
  views::View* EventHandlerAt(const gfx::Point& point_in_screen) {
    views::View* root = browser_view()->GetWidget()->GetRootView();
    gfx::Point local = point_in_screen;
    views::View::ConvertPointFromScreen(root, &local);
    return root->GetEventHandlerForPoint(local);
  }

  // Growser-gh61
  views::Widget* ShowPinEditor(base::FunctionRef<void()> show) {
    views::Widget* editor = nullptr;
    views::AnyWidgetObserver observer(views::test::AnyWidgetTestPasskey{});
    observer.set_shown_callback(
        base::BindLambdaForTesting([&](views::Widget* widget) {
          if (widget->GetName() == "SidebarEditPinBubble") {
            editor = widget;
          }
        }));
    show();
    EXPECT_TRUE(base::test::RunUntil([&] { return editor != nullptr; }));
    return editor;
  }

  // Growser-gh61
  views::Widget* OpenPinEditorForEntry(int index) {
    return ShowPinEditor([&] {
      views::View* entry = EntryAt(index);
      entry->ShowContextMenu(entry->GetBoundsInScreen().CenterPoint(),
                             ui::mojom::MenuSourceType::kMouse);
    });
  }

  std::vector<content::WebContents*> PinnedContents() {
    std::vector<content::WebContents*> contents;
    for (int i = 0; i < tab_model()->IndexOfFirstNonPinnedTab(); i++) {
      contents.push_back(tab_model()->GetWebContentsAt(i));
    }
    return contents;
  }
};

// Growser-gh104: pins send navigations to other sites to regular tabs.
class SidebarPinnedTabNavigationBrowserTest
    : public SidebarPinnedTabsBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    SidebarPinnedTabsBrowserTest::SetUpOnMainThread();
    host_resolver()->AddRule("*", "127.0.0.1");
    ASSERT_TRUE(embedded_test_server()->Start());
    SetShowPinnedTabs(true);

    const auto home =
        embedded_test_server()->GetURL("app.test", "/title1.html");
    ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
        browser(), home, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
        ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
    pin_ = tab_model()->GetActiveTab()->GetHandle();
    tab_model()->SetTabPinned(tab_model()->active_index(), true);
    tab_model()->ActivateTabAt(tab_model()->IndexOfFirstNonPinnedTab());
    RunLayout();

    const int pin_index = tab_model()->GetIndexOfTab(pin_.Get());
    ASSERT_GE(pin_index, 0);
    ASSERT_LT(pin_index, HostedBySidebar());
    auto* entry = EntryAt(pin_index);
    const auto center = entry->GetLocalBounds().CenterPoint();
    ASSERT_TRUE(entry->OnMousePressed(
        MouseEventAt(ui::EventType::kMousePressed, center)));
    entry->OnMouseReleased(MouseEventAt(ui::EventType::kMouseReleased, center));
    ASSERT_EQ(pin_.Get(), tab_model()->GetActiveTab());
  }

  content::WebContents* pinned_contents() { return pin_.Get()->GetContents(); }

  void OpenFromBrowser(const GURL& url, ui::PageTransition transition) {
    browser()->OpenURL(
        content::OpenURLParams::CreateBrowserInitiated(
            url, ui::mojom::WindowOpenDisposition::kCurrentTab, transition),
        /*navigation_handle_callback=*/{});
  }

  void ExpectRegularTabForNavigation(const GURL& destination,
                                     base::FunctionRef<void()> navigate) {
    ASSERT_TRUE(pin_.Get());
    tab_model()->ActivateTabAt(tab_model()->GetIndexOfTab(pin_.Get()));
    auto* original_contents = pinned_contents();
    const auto original_url = original_contents->GetLastCommittedURL();
    const auto& controller = original_contents->GetController();
    const auto original_entry_id =
        controller.GetLastCommittedEntry()->GetUniqueID();
    const int original_count = tab_model()->count();

    content::TestNavigationObserver observer(destination);
    observer.WatchExistingWebContents();
    observer.StartWatchingNewWebContents();
    navigate();
    observer.Wait();

    EXPECT_TRUE(observer.last_navigation_succeeded());
    EXPECT_EQ(original_count + 1, tab_model()->count());
    EXPECT_FALSE(tab_model()->GetActiveTab()->IsPinned());
    EXPECT_EQ(destination,
              tab_model()->GetActiveWebContents()->GetLastCommittedURL());
    ASSERT_TRUE(pin_.Get());
    EXPECT_TRUE(pin_.Get()->IsPinned());
    ASSERT_EQ(original_contents, pinned_contents());
    EXPECT_EQ(original_url, pinned_contents()->GetLastCommittedURL());
    EXPECT_EQ(original_entry_id,
              controller.GetLastCommittedEntry()->GetUniqueID());
  }

  void ExpectNavigationStaysInPin(const GURL& destination,
                                  base::FunctionRef<void()> navigate) {
    ASSERT_TRUE(pin_.Get());
    tab_model()->ActivateTabAt(tab_model()->GetIndexOfTab(pin_.Get()));
    auto* pin = pinned_contents();
    auto* popup_blocker =
        blocked_content::PopupBlockerTabHelper::FromWebContents(pin);
    ASSERT_TRUE(popup_blocker);
    const auto blocked = popup_blocker->GetBlockedPopupsCount();
    const int tab_count = tab_model()->count();

    content::TestNavigationObserver observer(pin);
    navigate();
    observer.Wait();

    EXPECT_TRUE(observer.last_navigation_succeeded());
    EXPECT_EQ(destination, pin->GetLastCommittedURL());
    EXPECT_EQ(tab_count, tab_model()->count());
    EXPECT_EQ(pin, tab_model()->GetActiveWebContents());
    EXPECT_EQ(blocked, popup_blocker->GetBlockedPopupsCount());
  }

 private:
  tabs::TabHandle pin_;
};

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabNavigationBrowserTest,
                       KeepsSameSiteNavigationAndCrossSiteSubframesInPin) {
  auto* pin = pinned_contents();
  const int tab_count = tab_model()->count();
  const auto same_site =
      embedded_test_server()->GetURL("cdn.app.test", "/title2.html");
  ASSERT_TRUE(content::NavigateToURLFromRenderer(pin, same_site));
  EXPECT_EQ(pin, tab_model()->GetActiveWebContents());
  EXPECT_EQ(same_site, pin->GetLastCommittedURL());

  ASSERT_TRUE(content::ExecJs(pin, R"(
    const frame = document.createElement('iframe');
    frame.id = 'other-site';
    document.body.appendChild(frame);
  )"));
  const auto outside =
      embedded_test_server()->GetURL("outside.test", "/title3.html");
  ASSERT_TRUE(content::NavigateIframeToURL(pin, "other-site", outside));
  EXPECT_EQ(tab_count, tab_model()->count());
  EXPECT_EQ(same_site, pin->GetLastCommittedURL());
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabNavigationBrowserTest,
                       KeepsExistingCrossSiteHistoryInPin) {
  const auto previous =
      embedded_test_server()->GetURL("outside.test", "/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), previous, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  const auto home = embedded_test_server()->GetURL("app.test", "/title2.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), home));
  auto* history_pin = tab_model()->GetActiveWebContents();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  RunLayout();
  const int count = tab_model()->count();

  content::TestNavigationObserver observer(history_pin);
  history_pin->GetController().GoBack();
  observer.Wait();

  EXPECT_TRUE(observer.last_navigation_succeeded());
  EXPECT_EQ(previous, history_pin->GetLastCommittedURL());
  EXPECT_EQ(history_pin, tab_model()->GetActiveWebContents());
  EXPECT_EQ(count, tab_model()->count());
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabNavigationBrowserTest,
                       OpensCrossSiteScriptNavigationWithGestureInRegularTab) {
  const auto destination =
      embedded_test_server()->GetURL("outside.test", "/title2.html");
  ExpectRegularTabForNavigation(destination, [&] {
    EXPECT_TRUE(content::ExecJs(
        pinned_contents(),
        content::JsReplace("location.assign($1)", destination)));
  });
}

// Auto-submitted sign-in forms and scripted redirects have no gesture; they
// must finish in the pin instead of turning into blocked popups.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabNavigationBrowserTest,
                       KeepsCrossSiteNavigationWithoutGestureInPin) {
  const auto destination =
      embedded_test_server()->GetURL("outside.test", "/title2.html");
  ExpectNavigationStaysInPin(destination, [&] {
    ASSERT_TRUE(content::ExecJs(
        pinned_contents(),
        content::JsReplace("location.assign($1)", destination),
        content::EXECUTE_SCRIPT_NO_USER_GESTURE));
  });
}

// A session that expired sends the click through the identity provider; the
// sign-in has to land back in the pin.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabNavigationBrowserTest,
                       KeepsRedirectOfSameSiteNavigationInPin) {
  const auto destination =
      embedded_test_server()->GetURL("outside.test", "/title2.html");
  const auto redirect = embedded_test_server()->GetURL(
      "app.test", "/server-redirect?" + destination.spec());
  ExpectNavigationStaysInPin(destination, [&] {
    ASSERT_TRUE(content::ExecJs(
        pinned_contents(),
        content::JsReplace("location.assign($1)", redirect)));
  });
}

// Loads that code starts on the tab (extensions' tabs.update, browser
// features) are not the user leaving the pin.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabNavigationBrowserTest,
                       KeepsProgrammaticLoadInPin) {
  const auto destination =
      embedded_test_server()->GetURL("outside.test", "/title2.html");
  ExpectNavigationStaysInPin(destination, [&] {
    pinned_contents()->GetController().LoadURL(
        destination, content::Referrer(), ui::PAGE_TRANSITION_LINK, {});
  });
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabNavigationBrowserTest,
                       OpensCrossSiteGestureNavigationFromPrivatePin) {
  auto* private_browser = CreateIncognitoBrowser(browser()->GetProfile());
  auto* private_tabs = private_browser->GetTabStripModel();
  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      private_browser,
      embedded_test_server()->GetURL("app.test", "/title1.html")));
  private_tabs->SetTabPinned(0, true);
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      private_browser, GURL(url::kAboutBlankURL),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  auto* private_view = BrowserView::GetBrowserViewForBrowser(private_browser);
  views::test::RunScheduledLayout(private_view);
  private_view->DeprecatedLayoutImmediately();
  auto* pin = private_tabs->GetWebContentsAt(0);
  private_tabs->ActivateTabAt(0);
  const int tab_count = private_tabs->count();

  const auto destination =
      embedded_test_server()->GetURL("outside.test", "/title2.html");
  content::TestNavigationObserver observer(destination);
  observer.StartWatchingNewWebContents();
  ASSERT_TRUE(content::ExecJs(
      pin, content::JsReplace("location.assign($1)", destination)));
  observer.Wait();

  EXPECT_EQ(tab_count + 1, private_tabs->count());
  EXPECT_EQ(destination, private_tabs->GetActiveWebContents()->GetURL());
  EXPECT_NE(destination, pin->GetLastCommittedURL());
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabNavigationBrowserTest,
                       OpensCrossSiteBrowserNavigationInRegularTab) {
  const auto typed_url =
      embedded_test_server()->GetURL("outside.test", "/title2.html");
  ExpectRegularTabForNavigation(typed_url, [&] {
    OpenFromBrowser(typed_url, ui::PAGE_TRANSITION_TYPED);
  });
  const auto bookmark =
      embedded_test_server()->GetURL("outside.test", "/title3.html");
  ExpectRegularTabForNavigation(bookmark, [&] {
    OpenFromBrowser(bookmark, ui::PAGE_TRANSITION_AUTO_BOOKMARK);
  });
}


IN_PROC_BROWSER_TEST_F(SidebarPinnedTabNavigationBrowserTest,
                       KeepsNewPinHomeAndItsRedirectInPin) {
  const int tab_count = tab_model()->count();
  const auto landing =
      embedded_test_server()->GetURL("canonical.test", "/title2.html");
  const auto home = embedded_test_server()->GetURL(
      "alias.test", "/server-redirect?" + landing.spec());

  content::TestNavigationObserver observer(landing);
  observer.WatchExistingWebContents();
  observer.StartWatchingNewWebContents();
  auto* pin =
      chrome::AddAndReturnTabAt(browser(), home, -1,
                                /*foreground=*/true,
                                /*group=*/std::nullopt, /*pinned=*/true);
  ASSERT_TRUE(pin);
  EditSidebarPin(browser(), pin, u"New pin", home, {});
  observer.Wait();

  ASSERT_TRUE(observer.last_navigation_succeeded());
  EXPECT_EQ(tab_count + 1, tab_model()->count());
  ASSERT_EQ(pin, tab_model()->GetActiveWebContents());
  EXPECT_TRUE(tab_model()->GetActiveTab()->IsPinned());
  EXPECT_EQ(landing, pin->GetLastCommittedURL());
  ASSERT_TRUE(GetPinnedTabHomeURL(pin));
  EXPECT_EQ(home, *GetPinnedTabHomeURL(pin));
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabNavigationBrowserTest,
                       KeepsEditedHomeAndItsRedirectInPin) {
  auto* pin = pinned_contents();
  const int tab_count = tab_model()->count();
  const auto landing =
      embedded_test_server()->GetURL("canonical.test", "/title2.html");
  const auto edited_home = embedded_test_server()->GetURL(
      "alias.test", "/server-redirect?" + landing.spec());

  content::TestNavigationObserver observer(landing);
  observer.WatchExistingWebContents();
  observer.StartWatchingNewWebContents();
  EditSidebarPin(browser(), pin, u"Edited pin", edited_home, {});
  observer.Wait();

  ASSERT_TRUE(observer.last_navigation_succeeded());
  ASSERT_EQ(tab_count, tab_model()->count());
  ASSERT_EQ(pin, tab_model()->GetActiveWebContents());
  EXPECT_TRUE(tab_model()->GetActiveTab()->IsPinned());
  ASSERT_TRUE(GetPinnedTabHomeURL(pin));
  EXPECT_EQ(edited_home, *GetPinnedTabHomeURL(pin));
  EXPECT_EQ(landing, pin->GetLastCommittedURL());

  const auto related =
      embedded_test_server()->GetURL("cdn.canonical.test", "/title3.html");
  ASSERT_TRUE(content::NavigateToURLFromRenderer(pin, related));
  EXPECT_EQ(tab_count, tab_model()->count());
  EXPECT_EQ(pin, tab_model()->GetActiveWebContents());
  EXPECT_EQ(related, pin->GetLastCommittedURL());
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabNavigationBrowserTest,
                       PreservesCrossSiteFormPostInRegularTab) {
  const auto destination =
      embedded_test_server()->GetURL("outside.test", "/echo");
  const auto submit_form = content::JsReplace(R"(
    const form = document.createElement('form');
    form.action = $1;
    form.method = 'post';
    const input = document.createElement('input');
    input.name = 'sent';
    input.value = 'from-pin';
    form.appendChild(input);
    document.body.appendChild(form);
    form.submit();
  )",
                                              destination);
  ExpectRegularTabForNavigation(destination, [&] {
    EXPECT_TRUE(content::ExecJs(pinned_contents(), submit_form));
  });

  auto* target = tab_model()->GetActiveWebContents();
  EXPECT_TRUE(
      target->GetController().GetLastCommittedEntry()->GetHasPostData());
  EXPECT_EQ("sent=from-pin",
            content::EvalJs(target, "document.body.textContent"));
}

// Growser-gh61, Growser-gh77: pins appear in the sidebar by default and stay
// there - the old "show pinned tabs" setting no longer sends them back to the
// tab strip.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       PinsStayInTheSidebarWhateverTheSetting) {
  RunLayout();
  EXPECT_EQ(kPinnedTabCount, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());
  ExpectNoTabLostOrDoubled();

  SetShowPinnedTabs(false);
  EXPECT_EQ(kPinnedTabCount, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());
  ExpectNoTabLostOrDoubled();
}

// Unpinning a tab the sidebar hosts returns it to the strip as a normal tab.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest, UnpinReturnsTheTab) {
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());

  tab_model()->SetTabPinned(0, false);
  RunLayout();

  EXPECT_EQ(kPinnedTabCount - 1, tab_model()->IndexOfFirstNonPinnedTab());
  EXPECT_EQ(kPinnedTabCount - 1, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());
}

// Growser-gh61
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       ClosingAppPinDiscardsAndReopensAtOriginalURL) {
  SetShowPinnedTabs(true);
  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL original_url = embedded_test_server()->GetURL("/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), original_url,
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));

  auto* app_tab = tab_model()->GetActiveTab();
  const auto app_handle = app_tab->GetHandle();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  const int app_index = tab_model()->GetIndexOfTab(app_tab);
  ASSERT_EQ(kPinnedTabCount, app_index);
  RunLayout();
  ASSERT_EQ(kPinnedTabCount + 1, HostedBySidebar());
  ASSERT_TRUE(tab_model()->ContainsIndex(app_index + 1));
  const auto next_handle =
      tab_model()->GetTabAtIndex(app_index + 1)->GetHandle();
  const int tab_count = tab_model()->count();

  ASSERT_TRUE(ui_test_utils::NavigateToURL(
      browser(), embedded_test_server()->GetURL("/title2.html")));
  const GURL visited_url = embedded_test_server()->GetURL("/title3.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), visited_url));
  ASSERT_EQ(app_tab, tab_model()->GetActiveTab());
  ASSERT_EQ(visited_url, app_tab->GetContents()->GetLastCommittedURL());

  chrome::CloseTab(browser());
  ASSERT_TRUE(base::test::RunUntil([&]() {
    auto* tab = app_handle.Get();
    return tab && tab->GetContents()->WasDiscarded();
  }));
  EXPECT_EQ(next_handle, tab_model()->GetActiveTab()->GetHandle());
  EXPECT_EQ(tab_count, tab_model()->count());
  EXPECT_TRUE(app_handle.Get()->IsPinned());
  EXPECT_EQ(kPinnedTabCount + 1, HostedBySidebar());

  content::TestNavigationObserver reopen(app_handle.Get()->GetContents());
  views::View* entry = EntryAt(app_index);
  const gfx::Point center = entry->GetLocalBounds().CenterPoint();
  entry->OnMousePressed(MouseEventAt(ui::EventType::kMousePressed, center));
  entry->OnMouseReleased(MouseEventAt(ui::EventType::kMouseReleased, center));
  ASSERT_EQ(app_handle, tab_model()->GetActiveTab()->GetHandle());
  reopen.Wait();
  EXPECT_TRUE(reopen.last_navigation_succeeded());
  EXPECT_EQ(original_url, reopen.last_navigation_url());
}

// Growser-gh61
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       RepeatedCloseTabClosesWindowWithDiscardedPin) {
  SetShowPinnedTabs(false);
  const auto handle = tab_model()->GetTabAtIndex(0)->GetHandle();
  for (int index = tab_model()->count() - 1; index > 0; --index) {
    tab_model()->CloseWebContentsAt(
        index, TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
  }
  ASSERT_EQ(1, tab_model()->count());
  SetShowPinnedTabs(true);
  ASSERT_EQ(1, HostedBySidebar());

  chrome::ExecuteCommand(browser(), IDC_CLOSE_TAB);
  ASSERT_TRUE(base::test::RunUntil([&]() {
    auto* tab = handle.Get();
    return tab && tab->GetContents()->WasDiscarded();
  }));
  EXPECT_TRUE(handle.Get()->IsPinned());
  EXPECT_NE(handle, tab_model()->GetActiveTab()->GetHandle());
  EXPECT_FALSE(tab_model()->GetActiveTab()->IsPinned());
  EXPECT_EQ(2, tab_model()->count());
  EXPECT_EQ(1, HostedBySidebar());

  const auto* prefs = browser()->GetProfile()->GetPrefs();
  EXPECT_TRUE(prefs->GetBoolean(kEnableWindowClosingConfirm));
  auto* profile = browser()->GetProfile();
  const auto window = browser()->GetWeakPtr();
  chrome::ExecuteCommand(browser(), IDC_CLOSE_TAB);
  ASSERT_TRUE(base::test::RunUntil([&] { return !window; }));
  EXPECT_FALSE(handle.Get());
  const auto saved_pins = PinnedTabCodec::ReadPinnedTabs(profile);
  ASSERT_EQ(1u, saved_pins.size());
  EXPECT_EQ(GURL(url::kAboutBlankURL), saved_pins[0].url);
}

// Growser-gh61
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       RepeatedCloseTabDoesNotReactivateDiscardedPins) {
  SetShowPinnedTabs(false);
  while (tab_model()->count() > 2) {
    tab_model()->CloseWebContentsAt(tab_model()->count() - 1,
                                   TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
  }
  ASSERT_EQ(2, tab_model()->IndexOfFirstNonPinnedTab());
  SetShowPinnedTabs(true);
  const auto first_pin = tab_model()->GetTabAtIndex(0)->GetHandle();
  const auto second_pin = tab_model()->GetTabAtIndex(1)->GetHandle();

  tab_model()->ActivateTabAt(0);
  chrome::ExecuteCommand(browser(), IDC_CLOSE_TAB);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return first_pin.Get()->GetContents()->WasDiscarded(); }));
  ASSERT_EQ(second_pin, tab_model()->GetActiveTab()->GetHandle());

  chrome::ExecuteCommand(browser(), IDC_CLOSE_TAB);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return second_pin.Get()->GetContents()->WasDiscarded(); }));
  ASSERT_FALSE(tab_model()->GetActiveTab()->IsPinned());
  EXPECT_TRUE(first_pin.Get()->GetContents()->WasDiscarded());

  const auto window = browser()->GetWeakPtr();
  chrome::ExecuteCommand(browser(), IDC_CLOSE_TAB);
  EXPECT_TRUE(base::test::RunUntil([&] { return !window; }));
}

// Growser-gh77: every pin lives in the sidebar, so closing one keeps it even
// while the sidebar hosts none yet - a new window before its first layout.
// Deciding by the hosted count closed such a pin (Ctrl+W on Windows).
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       ClosingAPinKeepsItBeforeTheSidebarHostsIt) {
  SetShowPinnedTabs(true);
  GetSidebarPinnedTabsView()->SetVisible(false);
  ASSERT_EQ(0, HostedBySidebar());

  tab_model()->CloseWebContentsAt(0, TabCloseTypes::CLOSE_USER_GESTURE);
  base::RunLoop().RunUntilIdle();
  EXPECT_EQ(kPinnedTabCount, tab_model()->IndexOfFirstNonPinnedTab());
  EXPECT_TRUE(
      brave_tabs::ResolveSharedPinnedTab(tab_model()->GetWebContentsAt(0))
          ->WasDiscarded());
}

// Growser-gh61: pinning remembers where the pin starts, not what the page is
// called - a label is only what the user typed, and the title keeps changing.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest, PinningStoresNoLabel) {
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("data:text/html,<title>Inbox (1)</title>"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  auto* contents = tab_model()->GetActiveWebContents();
  ASSERT_EQ(u"Inbox (1)", contents->GetTitle());
  tab_model()->SetTabPinned(tab_model()->active_index(), true);

  ASSERT_TRUE(GetPinnedTabHomeURL(contents));
  EXPECT_FALSE(GetPinnedTabLabel(contents));
}

// Growser-gh61: a session restore that starts without the launch's
// about:blank tab.
class SidebarPinSessionRestoreBrowserTest : public SidebarBrowserTest {
 public:
  SidebarPinSessionRestoreBrowserTest() {
    set_open_about_blank_on_browser_launch(false);
  }
};

// Growser-gh29: a startup restore loads only the selected tab. The others stay
// discarded, keeping their history, until the user selects them.
IN_PROC_BROWSER_TEST_F(SidebarPinSessionRestoreBrowserTest,
                       PRE_StartupRestoreLeavesBackgroundTabsUnloaded) {
  SessionStartupPref::SetStartupPref(
      browser()->GetProfile(), SessionStartupPref(SessionStartupPref::LAST));
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("about:blank#a")));
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("about:blank#b1"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("about:blank#b2")));
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("about:blank#c"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  ASSERT_EQ(3, tab_model()->count());
  base::RunLoop().RunUntilIdle();
}

// Growser-gh29
IN_PROC_BROWSER_TEST_F(SidebarPinSessionRestoreBrowserTest,
                       StartupRestoreLeavesBackgroundTabsUnloaded) {
  ASSERT_EQ(3, tab_model()->count());
  ASSERT_EQ(2, tab_model()->active_index());
  EXPECT_FALSE(tab_model()->GetWebContentsAt(2)->WasDiscarded());
  for (int i : {0, 1}) {
    auto* contents = tab_model()->GetWebContentsAt(i);
    EXPECT_TRUE(contents->WasDiscarded()) << "tab " << i << " was loaded";
    EXPECT_FALSE(contents->IsLoading()) << "tab " << i;
  }

  auto* second = tab_model()->GetWebContentsAt(1);
  EXPECT_TRUE(second->GetController().CanGoBack());
  tab_model()->ActivateTabAt(1);
  EXPECT_TRUE(content::WaitForLoadStop(second));
  EXPECT_FALSE(second->WasDiscarded());
  EXPECT_EQ(GURL("about:blank#b2"), second->GetLastCommittedURL());
  EXPECT_TRUE(second->GetController().CanGoBack());
}

// Growser-gh88: a disabled sidebar keeps its pins out of session restore until the
// user enables the sidebar again.
class SidebarPinSuspensionBrowserTest : public SidebarBrowserTest {
 public:
  SidebarPinSuspensionBrowserTest() {
    set_open_about_blank_on_browser_launch(false);
  }

 protected:
  bool ShouldForceShowAlwaysOption() const override { return false; }
};

IN_PROC_BROWSER_TEST_F(SidebarPinSuspensionBrowserTest,
                       ToolbarHideSuspendsPinWithBeforeUnloadHandler) {
  using ShowOption = SidebarService::ShowSidebarOption;
  auto* profile = browser()->GetProfile();
  auto* prefs = profile->GetPrefs();
  prefs->SetBoolean(kSidebarShowPinnedTabs, true);
  prefs->SetBoolean(kShowSidePanelButton, true);
  auto* service = SidebarServiceFactory::GetForProfile(profile);
  service->SetSidebarShowOption(ShowOption::kShowAlways);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("about:blank")));

  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL home = embedded_test_server()->GetURL("/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), home, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  const auto handle = tab_model()->GetActiveTab()->GetHandle();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  auto* contents = handle.Get()->GetContents();

  // Registering a beforeunload handler does not itself cancel the close.
  ASSERT_TRUE(content::ExecJs(
      contents, "window.addEventListener('beforeunload', () => {});"));
  ASSERT_TRUE(
      base::test::RunUntil([&] { return contents->NeedToFireBeforeUnload(); }));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return controller()->pinned_tab_count_hosted_by_sidebar() == 1; }));

  auto* button = GetSidePanelToolbarButton();
  ASSERT_TRUE(button);
  ASSERT_TRUE(button->GetVisible());
  button->button_controller()->NotifyClick();
  EXPECT_EQ(ShowOption::kShowNever, service->GetSidebarShowOption());
  ASSERT_TRUE(base::test::RunUntil([&] { return !handle.Get(); }));
  EXPECT_EQ(0, tab_model()->IndexOfFirstNonPinnedTab());
  ASSERT_EQ(1u, prefs->GetList(kSidebarSuspendedPins).size());

  button->button_controller()->NotifyClick();
  EXPECT_EQ(ShowOption::kShowAlways, service->GetSidebarShowOption());
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tab_model()->IndexOfFirstNonPinnedTab() == 1 &&
           prefs->GetList(kSidebarSuspendedPins).empty();
  }));
  auto* restored_home = GetPinnedTabHomeURL(tab_model()->GetWebContentsAt(0));
  ASSERT_TRUE(restored_home);
  EXPECT_EQ(home, *restored_home);
}

IN_PROC_BROWSER_TEST_F(SidebarPinSuspensionBrowserTest,
                       ToolbarHideKeepsPinWhenBeforeUnloadIsCancelled) {
  using ShowOption = SidebarService::ShowSidebarOption;
  auto* profile = browser()->GetProfile();
  auto* prefs = profile->GetPrefs();
  prefs->SetBoolean(kSidebarShowPinnedTabs, true);
  prefs->SetBoolean(kShowSidePanelButton, true);
  auto* service = SidebarServiceFactory::GetForProfile(profile);
  service->SetSidebarShowOption(ShowOption::kShowAlways);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("about:blank")));

  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL home = embedded_test_server()->GetURL("/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), home, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  const auto handle = tab_model()->GetActiveTab()->GetHandle();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  auto* contents = handle.Get()->GetContents();
  ASSERT_TRUE(content::ExecJs(contents, R"(
    window.onbeforeunload = event => {
      event.preventDefault();
      event.returnValue = 'unsaved';
    };
  )"));
  content::PrepContentsForBeforeUnloadTest(contents);
  ASSERT_TRUE(
      base::test::RunUntil([&] { return contents->NeedToFireBeforeUnload(); }));
  auto* dialog_manager =
      contents->GetDelegate()->GetJavaScriptDialogManager(contents);
  ASSERT_TRUE(dialog_manager);

  auto* button = GetSidePanelToolbarButton();
  ASSERT_TRUE(button);
  button->button_controller()->NotifyClick();
  EXPECT_EQ(ShowOption::kShowNever, service->GetSidebarShowOption());
  ASSERT_TRUE(ui_test_utils::WaitForAppModalDialog());
  ASSERT_EQ(1u, prefs->GetList(kSidebarSuspendedPins).size());
  ASSERT_TRUE(dialog_manager->HandleJavaScriptDialog(
      contents, /*accept=*/false, /*prompt_override=*/nullptr));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return prefs->GetList(kSidebarSuspendedPins).empty(); }));
  ASSERT_TRUE(handle.Get());
  ASSERT_EQ(contents, handle.Get()->GetContents());
  EXPECT_TRUE(handle.Get()->IsPinned());
  ASSERT_TRUE(content::ExecJs(contents, "window.onbeforeunload = null;"));

  button->button_controller()->NotifyClick();
  ASSERT_EQ(ShowOption::kShowAlways, service->GetSidebarShowOption());
  base::RunLoop().RunUntilIdle();
  EXPECT_EQ(1, tab_model()->IndexOfFirstNonPinnedTab());
  EXPECT_EQ(contents, tab_model()->GetWebContentsAt(0));
}

IN_PROC_BROWSER_TEST_F(SidebarPinSuspensionBrowserTest,
                       RapidToolbarToggleSuspendsLivePinAgain) {
  using ShowOption = SidebarService::ShowSidebarOption;
  auto* profile = browser()->GetProfile();
  auto* prefs = profile->GetPrefs();
  prefs->SetBoolean(kSidebarShowPinnedTabs, true);
  prefs->SetBoolean(kShowSidePanelButton, true);
  auto* service = SidebarServiceFactory::GetForProfile(profile);
  service->SetSidebarShowOption(ShowOption::kShowAlways);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("about:blank")));

  auto* button = GetSidePanelToolbarButton();
  ASSERT_TRUE(button);
  button->button_controller()->NotifyClick();
  ASSERT_EQ(ShowOption::kShowNever, service->GetSidebarShowOption());
  ASSERT_TRUE(prefs->GetBoolean(kSidebarPinsSuspendedForNever));

  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), GURL("about:blank#rapid-toggle-pin"),
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  const auto handle = tab_model()->GetActiveTab()->GetHandle();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);

  // The second click arrives before the posted restore from the first click.
  button->button_controller()->NotifyClick();
  ASSERT_EQ(ShowOption::kShowAlways, service->GetSidebarShowOption());
  button->button_controller()->NotifyClick();
  ASSERT_EQ(ShowOption::kShowNever, service->GetSidebarShowOption());
  ASSERT_TRUE(base::test::RunUntil([&] { return !handle.Get(); }));
  EXPECT_EQ(0, tab_model()->IndexOfFirstNonPinnedTab());
  EXPECT_EQ(1u, prefs->GetList(kSidebarSuspendedPins).size());
}

IN_PROC_BROWSER_TEST_F(SidebarPinSuspensionBrowserTest,
                       DeferredClosePreservesSidebarPin) {
  using ShowOption = SidebarService::ShowSidebarOption;
  auto* profile = browser()->GetProfile();
  auto* profile_prefs = profile->GetPrefs();
  profile_prefs->SetBoolean(kSidebarShowPinnedTabs, true);
  auto* service = SidebarServiceFactory::GetForProfile(profile);
  service->SetSidebarShowOption(ShowOption::kShowAlways);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("about:blank")));

  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL home = embedded_test_server()->GetURL("/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), home, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  auto* contents = tab_model()->GetActiveWebContents();
  const auto handle = tab_model()->GetActiveTab()->GetHandle();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  EditSidebarPin(browser(), contents, u"Deferred pin", home, {});

  // A pagehide listener defers close without asking the user for confirmation.
  ASSERT_TRUE(content::ExecJs(
      contents, "window.addEventListener('pagehide', () => {});"));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return contents->NeedToFireBeforeUnloadOrUnloadEvents(); }));
  ASSERT_FALSE(contents->NeedToFireBeforeUnload());

  service->SetSidebarShowOption(ShowOption::kShowNever);
  ASSERT_TRUE(base::test::RunUntil([&] { return !handle.Get(); }));
  EXPECT_EQ(0, tab_model()->IndexOfFirstNonPinnedTab());
  ASSERT_EQ(1u, profile_prefs->GetList(kSidebarSuspendedPins).size());

  service->SetSidebarShowOption(ShowOption::kShowAlways);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tab_model()->IndexOfFirstNonPinnedTab() == 1 &&
           profile_prefs->GetList(kSidebarSuspendedPins).empty();
  }));
  EXPECT_EQ(2, tab_model()->count());
  auto* restored = tab_model()->GetWebContentsAt(0);
  const auto* restored_home = GetPinnedTabHomeURL(restored);
  const auto* restored_label = GetPinnedTabLabel(restored);
  ASSERT_TRUE(restored_home);
  ASSERT_TRUE(restored_label);
  EXPECT_EQ(home, *restored_home);
  EXPECT_EQ(u"Deferred pin", *restored_label);
}

IN_PROC_BROWSER_TEST_F(SidebarPinSuspensionBrowserTest,
                       PRE_ReenablingSidebarAfterRestartRestoresPins) {
  auto* profile = browser()->GetProfile();
  profile->GetPrefs()->SetBoolean(kSidebarShowPinnedTabs, true);
  SessionStartupPref::SetStartupPref(
      profile, SessionStartupPref(SessionStartupPref::LAST));
  auto* service = SidebarServiceFactory::GetForProfile(profile);
  service->SetSidebarShowOption(SidebarService::ShowSidebarOption::kShowAlways);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                         GURL("about:blank#ordinary-tab")));

  const GURL first_url("about:blank#first-suspended-pin");
  const GURL second_url("about:blank#second-suspended-pin");
  for (const GURL& url : {first_url, second_url}) {
    ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
        browser(), url, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
        ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
    tab_model()->SetTabPinned(tab_model()->active_index(), true);
  }

  SkBitmap custom_icon;
  custom_icon.allocN32Pixels(16, 16);
  custom_icon.eraseColor(SK_ColorMAGENTA);
  const auto encoded_icon =
      gfx::PNGCodec::EncodeBGRASkBitmap(custom_icon, false);
  ASSERT_TRUE(encoded_icon);
  EditSidebarPin(browser(), tab_model()->GetWebContentsAt(0), u"First pin",
                 first_url, {});
  EditSidebarPin(browser(), tab_model()->GetWebContentsAt(1), u"Second pin",
                 second_url, base::Base64Encode(*encoded_icon));
  base::RunLoop().RunUntilIdle();
  ASSERT_EQ(2u, profile->GetPrefs()->GetList(prefs::kPinnedTabs).size());

  service->SetSidebarShowOption(SidebarService::ShowSidebarOption::kShowNever);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tab_model()->IndexOfFirstNonPinnedTab() == 0 &&
           profile->GetPrefs()->GetList(kSidebarSuspendedPins).size() == 2;
  }));
  ASSERT_EQ(1, tab_model()->count());
  EXPECT_EQ(GURL("about:blank#ordinary-tab"),
            tab_model()->GetActiveWebContents()->GetVisibleURL());
}

IN_PROC_BROWSER_TEST_F(SidebarPinSuspensionBrowserTest,
                       ReenablingSidebarAfterRestartRestoresPins) {
  auto* profile = browser()->GetProfile();
  auto* service = SidebarServiceFactory::GetForProfile(profile);
  ASSERT_EQ(SidebarService::ShowSidebarOption::kShowNever,
            service->GetSidebarShowOption());
  ASSERT_EQ(0, tab_model()->IndexOfFirstNonPinnedTab());
  ASSERT_EQ(2u, profile->GetPrefs()->GetList(kSidebarSuspendedPins).size());

  service->SetSidebarShowOption(SidebarService::ShowSidebarOption::kShowAlways);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tab_model()->IndexOfFirstNonPinnedTab() == 2 &&
           profile->GetPrefs()->GetList(kSidebarSuspendedPins).empty();
  }));
  auto* first = tab_model()->GetWebContentsAt(0);
  auto* second = tab_model()->GetWebContentsAt(1);
  ASSERT_TRUE(GetPinnedTabHomeURL(first));
  ASSERT_TRUE(GetPinnedTabHomeURL(second));
  ASSERT_TRUE(GetPinnedTabLabel(first));
  ASSERT_TRUE(GetPinnedTabLabel(second));
  EXPECT_EQ(GURL("about:blank#first-suspended-pin"),
            *GetPinnedTabHomeURL(first));
  EXPECT_EQ(GURL("about:blank#second-suspended-pin"),
            *GetPinnedTabHomeURL(second));
  EXPECT_EQ(u"First pin", *GetPinnedTabLabel(first));
  EXPECT_EQ(u"Second pin", *GetPinnedTabLabel(second));
  const auto icon = GetPinnedTabCustomIcon(second);
  ASSERT_FALSE(icon.isNull());
  EXPECT_EQ(SK_ColorMAGENTA,
            icon.GetRepresentation(1.0f).GetBitmap().getColor(0, 0));
}

// Growser-gh88: an enabled startup can find pins that were saved before a stopped
// re-enable operation finished. Use the real codec to build that saved state.
IN_PROC_BROWSER_TEST_F(SidebarPinSuspensionBrowserTest,
                       PRE_EnabledStartupRestoresSuspendedPins) {
  auto* profile = browser()->GetProfile();
  auto* profile_prefs = profile->GetPrefs();
  profile_prefs->SetBoolean(kSidebarShowPinnedTabs, true);
  SidebarServiceFactory::GetForProfile(profile)->SetSidebarShowOption(
      SidebarService::ShowSidebarOption::kShowAlways);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                         GURL("about:blank#pending-restore")));
  const int index = tab_model()->active_index();
  tab_model()->SetTabPinned(index, true);
  base::RunLoop().RunUntilIdle();
  PinnedTabCodec::WritePinnedTabs(profile);
  auto saved = profile_prefs->GetList(prefs::kPinnedTabs).Clone();
  ASSERT_EQ(1u, saved.size());

  tab_model()->SetTabPinned(tab_model()->active_index(), false);
  base::RunLoop().RunUntilIdle();
  PinnedTabCodec::WritePinnedTabs(profile);
  ASSERT_TRUE(profile_prefs->GetList(prefs::kPinnedTabs).empty());
  profile_prefs->SetList(kSidebarSuspendedPins, std::move(saved));
  profile_prefs->CommitPendingWrite();
}

IN_PROC_BROWSER_TEST_F(SidebarPinSuspensionBrowserTest,
                       EnabledStartupRestoresSuspendedPins) {
  auto* profile = browser()->GetProfile();
  auto* service = SidebarServiceFactory::GetForProfile(profile);
  ASSERT_EQ(SidebarService::ShowSidebarOption::kShowAlways,
            service->GetSidebarShowOption());
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tab_model()->IndexOfFirstNonPinnedTab() == 1 &&
           profile->GetPrefs()->GetList(kSidebarSuspendedPins).empty();
  }));
  auto* restored = GetPinnedTabHomeURL(tab_model()->GetWebContentsAt(0));
  ASSERT_TRUE(restored);
  EXPECT_EQ(GURL("about:blank#pending-restore"), *restored);
}

// Growser-gh88: older profiles could keep live pins while Never was selected.
IN_PROC_BROWSER_TEST_F(SidebarPinSuspensionBrowserTest,
                       PRE_StartupKeepsLegacyNeverPins) {
  using ShowOption = SidebarService::ShowSidebarOption;
  auto* profile = browser()->GetProfile();
  auto* profile_prefs = profile->GetPrefs();
  profile_prefs->SetBoolean(kSidebarShowPinnedTabs, true);
  SessionStartupPref::SetStartupPref(
      profile, SessionStartupPref(SessionStartupPref::LAST));
  auto* service = SidebarServiceFactory::GetForProfile(profile);
  service->SetSidebarShowOption(ShowOption::kShowAlways);
  service->SetSidebarShowOption(ShowOption::kShowNever);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return profile_prefs->GetBoolean(kSidebarPinsSuspendedForNever);
  }));

  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                         GURL("about:blank#legacy-never-pin")));
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  base::RunLoop().RunUntilIdle();
  ASSERT_EQ(1, tab_model()->IndexOfFirstNonPinnedTab());
  ASSERT_EQ(1u, profile_prefs->GetList(prefs::kPinnedTabs).size());
  ASSERT_TRUE(profile_prefs->GetList(kSidebarSuspendedPins).empty());

  profile_prefs->ClearPref(kSidebarPinsSuspendedForNever);
  profile_prefs->CommitPendingWrite();
}

IN_PROC_BROWSER_TEST_F(SidebarPinSuspensionBrowserTest,
                       StartupKeepsLegacyNeverPins) {
  auto* profile = browser()->GetProfile();
  auto* profile_prefs = profile->GetPrefs();
  auto* service = SidebarServiceFactory::GetForProfile(profile);
  ASSERT_EQ(SidebarService::ShowSidebarOption::kShowNever,
            service->GetSidebarShowOption());
  base::RunLoop().RunUntilIdle();
  ASSERT_EQ(1, tab_model()->IndexOfFirstNonPinnedTab());
  EXPECT_EQ(GURL("about:blank#legacy-never-pin"),
            tab_model()->GetWebContentsAt(0)->GetVisibleURL());
  EXPECT_EQ(1u, profile_prefs->GetList(prefs::kPinnedTabs).size());
  EXPECT_TRUE(profile_prefs->GetList(kSidebarSuspendedPins).empty());
}

// Growser-gh61
class SidebarPinStartupBrowserTest
    : public SidebarBrowserTest,
      public testing::WithParamInterface<bool> {
 public:
  SidebarPinStartupBrowserTest() {
    set_open_about_blank_on_browser_launch(false);
  }

 protected:
  void SetUpDefaultCommandLine(base::CommandLine* command_line) override {
    SidebarBrowserTest::SetUpDefaultCommandLine(command_line);
    if (GetTestPreCount() == 0) {
      command_line->RemoveSwitch(switches::kDisableDefaultApps);
    }
  }
};

// Growser-gh61
IN_PROC_BROWSER_TEST_P(SidebarPinStartupBrowserTest,
                       PRE_RestartRestoresSidebarPinState) {
  auto* profile = browser()->GetProfile();
  profile->GetPrefs()->SetBoolean(kSidebarShowPinnedTabs, GetParam());
  SessionStartupPref::SetStartupPref(
      profile, SessionStartupPref(GetParam() ? SessionStartupPref::LAST
                                            : SessionStartupPref::DEFAULT));
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                         GURL("about:blank#ordinary-tab")));
  const GURL first_url("about:blank#first-pin");
  const GURL second_url("about:blank#second-pin");

  SkBitmap custom_icon;
  custom_icon.allocN32Pixels(16, 16);
  custom_icon.eraseColor(SK_ColorMAGENTA);
  // Growser-gh88
  const auto encoded_icon =
      gfx::PNGCodec::EncodeBGRASkBitmap(custom_icon, false);
  ASSERT_TRUE(encoded_icon);

  for (const GURL& url : {first_url, second_url}) {
    ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
        browser(), url, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
        ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
    tab_model()->ExecuteContextMenuCommand(tab_model()->active_index(),
                                           TabStripModel::CommandTogglePinned);
  }
  base::RunLoop().RunUntilIdle();
  const auto pinned_from_tab_strip = PinnedTabCodec::ReadPinnedTabs(profile);
  ASSERT_EQ(2u, pinned_from_tab_strip.size());
  EXPECT_EQ(first_url, pinned_from_tab_strip[0].url);
  EXPECT_EQ(second_url, pinned_from_tab_strip[1].url);

  EditSidebarPin(browser(), tab_model()->GetWebContentsAt(0), u"First pin",
                 first_url, {});
  EditSidebarPin(browser(), tab_model()->GetWebContentsAt(1), u"Second pin",
                 second_url, base::Base64Encode(*encoded_icon));
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(),
                                         GURL("about:blank#visited-page")));
  base::RunLoop().RunUntilIdle();
  const auto before_move = PinnedTabCodec::ReadPinnedTabs(profile);
  ASSERT_EQ(2u, before_move.size());
  ASSERT_EQ(first_url, before_move.front().url);

  tab_model()->MoveWebContentsAt(1, 0, /*select_after_move=*/false);
  base::RunLoop().RunUntilIdle();
  const auto after_move = PinnedTabCodec::ReadPinnedTabs(profile);
  ASSERT_EQ(2u, after_move.size());
  EXPECT_EQ(second_url, after_move[0].url);
  EXPECT_EQ(first_url, after_move[1].url);

  // Give the session a conflicting pin URL. Only Secure Preferences should
  // determine which pin URL is used when the browser next starts.
  auto* service = SessionServiceFactory::GetForProfile(profile);
  ASSERT_TRUE(service);
  service->AddTabExtraData(
      browser()->GetSessionID(),
      sessions::SessionTabHelper::IdForTab(tab_model()->GetWebContentsAt(0)),
      kPinnedTabHomeURLKey, "about:blank#stale-session-pin");
}

// Growser-gh61
IN_PROC_BROWSER_TEST_P(SidebarPinStartupBrowserTest,
                       RestartRestoresSidebarPinState) {
  ASSERT_EQ(2, tab_model()->IndexOfFirstNonPinnedTab());
  EXPECT_FALSE(tab_model()->GetActiveTab()->IsPinned());
  std::vector<GURL> ordinary_urls;
  for (const auto* tab : *tab_model()) {
    if (!tab->IsPinned()) {
      ordinary_urls.push_back(tab->GetContents()->GetVisibleURL());
    }
  }
  const GURL ordinary_url("about:blank#ordinary-tab");
  if (GetParam()) {
    EXPECT_THAT(ordinary_urls, testing::Contains(ordinary_url));
  } else {
    EXPECT_THAT(ordinary_urls, testing::Not(testing::Contains(ordinary_url)));
  }

  auto* second_pin = tab_model()->GetWebContentsAt(0);
  auto* first_pin = tab_model()->GetWebContentsAt(1);
  for (auto* pin : {first_pin, second_pin}) {
    EXPECT_TRUE(pin->WasDiscarded());
    EXPECT_FALSE(pin->IsLoading());
    ASSERT_TRUE(GetPinnedTabHomeURL(pin));
    ASSERT_TRUE(GetPinnedTabLabel(pin));
  }
  EXPECT_EQ(GURL("about:blank#second-pin"), second_pin->GetVisibleURL());
  EXPECT_EQ(GURL("about:blank#first-pin"), first_pin->GetVisibleURL());
  EXPECT_EQ(u"Second pin", *GetPinnedTabLabel(second_pin));
  EXPECT_EQ(u"First pin", *GetPinnedTabLabel(first_pin));
  const auto icon = GetPinnedTabCustomIcon(second_pin);
  ASSERT_FALSE(icon.isNull());
  EXPECT_EQ(SK_ColorMAGENTA,
            icon.GetRepresentation(1.0f).GetBitmap().getColor(0, 0));
}

// Growser-gh61
INSTANTIATE_TEST_SUITE_P(,
                         SidebarPinStartupBrowserTest,
                         testing::Bool());

// Growser-gh61
class PinTestImageFetcherService : public image_fetcher::ImageFetcherService {
 public:
  image_fetcher::ImageFetcher* GetImageFetcher(
      image_fetcher::ImageFetcherConfig config) override {
    return &fetcher;
  }

  testing::NiceMock<image_fetcher::MockImageFetcher> fetcher;
};

// Growser-gh61
class SidebarDefaultPinsBrowserTest : public SidebarBrowserTest {
  void SetUpDefaultCommandLine(base::CommandLine* command_line) override {
    SidebarBrowserTest::SetUpDefaultCommandLine(command_line);
    command_line->RemoveSwitch(switches::kDisableDefaultApps);
  }
};

// Growser-gh61
class SidebarColdPinFaviconBrowserTest : public SidebarDefaultPinsBrowserTest {
  void SetUpBrowserContextKeyedServices(
      content::BrowserContext* context) override {
    SidebarDefaultPinsBrowserTest::SetUpBrowserContextKeyedServices(context);
    auto* profile = Profile::FromBrowserContext(context);
    ImageFetcherServiceFactory::GetInstance()->SetTestingFactory(
        profile->GetProfileKey(),
        base::BindRepeating(
            [](SimpleFactoryKey*) -> std::unique_ptr<KeyedService> {
              auto service = std::make_unique<PinTestImageFetcherService>();
              SkBitmap bitmap;
              bitmap.allocN32Pixels(32, 32);
              bitmap.eraseColor(SK_ColorMAGENTA);
              ON_CALL(service->fetcher,
                      FetchImageAndData_(testing::_, testing::_, testing::_,
                                         testing::_))
                  .WillByDefault(
                      [image = gfx::Image::CreateFrom1xBitmap(bitmap)](
                          const GURL& url,
                          image_fetcher::ImageDataFetcherCallback*,
                          image_fetcher::ImageFetcherCallback* callback,
                          image_fetcher::ImageFetcherParams) {
                        // Growser-gh61: asked of our faviconV2 proxy.
                        const GURL gmail_favicon = brave::GetProxiedFaviconURL(
                            GURL("https://mail.google.com/"));
                        std::move(*callback).Run(
                            url == gmail_favicon ? image : gfx::Image(), {});
                      });
              return service;
            }));
  }
};

// Growser-gh61
IN_PROC_BROWSER_TEST_F(SidebarColdPinFaviconBrowserTest,
                       FetchesFaviconForAnUnopenedStartupPin) {
  auto* pin = tab_model()->GetWebContentsAt(0);
  ASSERT_EQ(GURL("https://mail.google.com/"), pin->GetVisibleURL());
  ASSERT_TRUE(pin->WasDiscarded());
  auto* driver = favicon::ContentFaviconDriver::FromWebContents(pin);
  ASSERT_TRUE(driver);
  EXPECT_FALSE(driver->FaviconIsValid());

  views::test::RunScheduledLayout(browser_view());
  browser_view()->DeprecatedLayoutImmediately();
  auto* sidebar_pins = GetSidebarPinnedTabsView();
  ASSERT_GT(sidebar_pins->hosted_count(), 0);
  ASSERT_TRUE(base::test::RunUntil([&] {
    const auto icon = sidebar_pins->GetEntryForTesting(0)->GetImage(
        views::Button::STATE_NORMAL);
    return !icon.isNull() &&
           icon.GetRepresentation(1.0f).GetBitmap().getColor(4, 4) ==
               SK_ColorMAGENTA;
  }));
  EXPECT_TRUE(pin->WasDiscarded());
  EXPECT_FALSE(pin->IsLoading());
  EXPECT_NE(pin, tab_model()->GetActiveWebContents());
}

// Growser-gh58
IN_PROC_BROWSER_TEST_F(SidebarDefaultPinsBrowserTest,
                       NewProfileWindowShowsSidebarWithDefaultPins) {
  auto* profile_manager = g_browser_process->profile_manager();
  Profile& profile = profiles::testing::CreateProfileSync(
      profile_manager, profile_manager->GenerateNextProfileDirectoryPath());
  EXPECT_TRUE(profile.GetPrefs()->GetBoolean(prefs::kCtrlTabMru));
  base::test::TestFuture<BrowserWindowInterface*> opened;
  // Match the profile picker's signed-out flow in an already running process.
  profiles::OpenBrowserWindowForProfile(
      opened.GetCallback(), /*always_create=*/false,
      /*is_new_profile=*/false, /*open_command_line_urls=*/false, &profile);
  auto* new_browser = opened.Get();
  ASSERT_TRUE(new_browser);
  EXPECT_EQ(&profile, new_browser->GetProfile());
  auto* model = new_browser->GetTabStripModel();
  EXPECT_EQ(7, model->IndexOfFirstNonPinnedTab());
  for (int i = 0; i < model->IndexOfFirstNonPinnedTab(); ++i) {
    EXPECT_TRUE(model->GetWebContentsAt(i)->WasDiscarded());
  }

  auto* view = static_cast<BraveBrowserView*>(
      BrowserView::GetBrowserViewForBrowser(new_browser));
  ASSERT_TRUE(view);
  auto* service = SidebarServiceFactory::GetForProfile(&profile);
  ASSERT_TRUE(service);
  EXPECT_EQ(SidebarService::ShowSidebarOption::kShowAlways,
            service->GetSidebarShowOption());
  EXPECT_TRUE(base::test::RunUntil([&] { return view->IsSidebarVisible(); }));
}

// Growser-gh61
IN_PROC_BROWSER_TEST_F(SidebarDefaultPinsBrowserTest,
                       SeedsAnEmptyPinListWithoutLoadingThePages) {
  constexpr auto kExpectedPins =
      std::to_array<std::pair<const char16_t*, const char*>>({
          {u"Gmail", "https://mail.google.com/"},
          {u"Calendar", "https://calendar.google.com/calendar/u/0"},
          {u"Notion", "https://app.notion.com"},
          {u"ChatGPT", "https://chatgpt.com/"},
          {u"Claude", "https://claude.ai/new"},
          {u"Telegram", "https://web.telegram.org/k/"},
          {u"WhatsApp", "https://web.whatsapp.com/"},
      });
  ASSERT_EQ(static_cast<int>(kExpectedPins.size()),
            tab_model()->IndexOfFirstNonPinnedTab());
  EXPECT_FALSE(tab_model()->GetActiveTab()->IsPinned());

  base::RunLoop().RunUntilIdle();
  const auto saved = PinnedTabCodec::ReadPinnedTabs(browser()->GetProfile());
  ASSERT_EQ(kExpectedPins.size(), saved.size());
  for (size_t i = 0; i < saved.size(); ++i) {
    auto* contents = tab_model()->GetWebContentsAt(static_cast<int>(i));
    const auto& [label, url] = kExpectedPins[i];
    ASSERT_TRUE(GetPinnedTabLabel(contents));
    EXPECT_EQ(label, *GetPinnedTabLabel(contents));
    EXPECT_EQ(GURL(url), contents->GetVisibleURL());
    EXPECT_EQ(GURL(url), saved[i].url);
    EXPECT_TRUE(contents->WasDiscarded());
    EXPECT_FALSE(contents->IsLoading());
  }
}

// Growser-gh61: a default pin is made without loading it. Unpinned, it is an
// ordinary discarded tab, and selecting it loads that entry as it stands - the
// renderer must accept it (the browser kills a renderer that commits an entry
// with no document sequence number).
IN_PROC_BROWSER_TEST_F(SidebarDefaultPinsBrowserTest,
                       AnUnpinnedUnopenedPinLoadsWhenSelected) {
  ASSERT_GT(tab_model()->IndexOfFirstNonPinnedTab(), 0);
  auto* contents = tab_model()->GetWebContentsAt(0);
  ASSERT_TRUE(contents->WasDiscarded());
  const tabs::TabHandle handle = tab_model()->GetTabAtIndex(0)->GetHandle();
  tab_model()->SetTabPinned(0, false);

  tab_model()->ActivateTabAt(tab_model()->GetIndexOfTab(handle.Get()));
  contents = handle.Get()->GetContents();
  // No network here: the page itself is an error page. What is asserted is
  // the renderer surviving the commit (NoRendererCrashesAssertion fails the
  // test otherwise).
  std::ignore = content::WaitForLoadStop(contents);
  EXPECT_FALSE(contents->IsCrashed());
}

// Growser-gh61: the default pins are a new profile's starting set. Unpinning
// them all is a choice the next launch keeps.
IN_PROC_BROWSER_TEST_F(SidebarDefaultPinsBrowserTest,
                       PRE_UnpinnedDefaultsStayGone) {
  ASSERT_GT(tab_model()->IndexOfFirstNonPinnedTab(), 0);
  while (tab_model()->IndexOfFirstNonPinnedTab() > 0) {
    tab_model()->SetTabPinned(0, false);
  }
  base::RunLoop().RunUntilIdle();
  ASSERT_TRUE(PinnedTabCodec::ReadPinnedTabs(browser()->GetProfile()).empty());
}

// Growser-gh61
IN_PROC_BROWSER_TEST_F(SidebarDefaultPinsBrowserTest,
                       UnpinnedDefaultsStayGone) {
  EXPECT_EQ(0, tab_model()->IndexOfFirstNonPinnedTab());
  EXPECT_TRUE(PinnedTabCodec::ReadPinnedTabs(browser()->GetProfile()).empty());
}

// Growser-gh61, Growser-gh77: an app pin edited in a window outlives that
// window. Pins are shared, so the profile's other window keeps it, edits
// included, and a reopened window shows the same pin again.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       ClosingAWindowKeepsItsEditedAppPin) {
  browser()->GetProfile()->GetPrefs()->SetBoolean(kEnableWindowClosingConfirm,
                                                  false);
  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL original_url = embedded_test_server()->GetURL("/title1.html");
  const GURL ordinary_url = embedded_test_server()->GetURL("/title2.html");
  const GURL visited_url = embedded_test_server()->GetURL("/title3.html");
  const GURL edited_url =
      embedded_test_server()->GetURL("/title3.html?edited-pin=1");
  const std::u16string edited_label = u"Kept app pin";
  SkBitmap custom_icon;
  custom_icon.allocN32Pixels(16, 16);
  custom_icon.eraseColor(SK_ColorMAGENTA);
  auto encoded_icon = gfx::PNGCodec::EncodeBGRASkBitmap(custom_icon, false);
  ASSERT_TRUE(encoded_icon);
  const std::string custom_icon_base64 = base::Base64Encode(*encoded_icon);

  auto* second_window = CreateBrowser(browser()->GetProfile());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(second_window, ordinary_url));
  auto* second_model = second_window->GetTabStripModel();
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      second_window, original_url,
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  const int pin_index = second_model->IndexOfFirstNonPinnedTab();
  second_model->SetTabPinned(second_model->active_index(), true);
  ASSERT_EQ(pin_index, second_model->active_index());
  ASSERT_TRUE(ui_test_utils::NavigateToURL(second_window, visited_url));
  EditSidebarPin(second_window, second_model->GetActiveWebContents(),
                 edited_label, edited_url, custom_icon_base64);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tab_model()->IndexOfFirstNonPinnedTab() == pin_index + 1;
  })) << "the first window never got the shared pin";

  CloseBrowserSynchronously(second_window);

  auto* kept = brave_tabs::ResolveSharedPinnedTab(
      tab_model()->GetWebContentsAt(pin_index));
  ASSERT_TRUE(kept);
  ASSERT_TRUE(GetPinnedTabHomeURL(kept));
  EXPECT_EQ(edited_url, *GetPinnedTabHomeURL(kept));
  ASSERT_TRUE(GetPinnedTabLabel(kept));
  EXPECT_EQ(edited_label, *GetPinnedTabLabel(kept));
  EXPECT_EQ(custom_icon_base64, GetPinnedTabEncodedIcon(kept));

  ui_test_utils::BrowserCreatedObserver reopened_window;
  chrome::RestoreTab(browser());
  auto* restored_model = reopened_window.Wait()->GetTabStripModel();
  ASSERT_TRUE(base::test::RunUntil([&] {
    return restored_model->IndexOfFirstNonPinnedTab() == pin_index + 1;
  })) << "the reopened window should show each shared pin once: pinned "
      << restored_model->IndexOfFirstNonPinnedTab() << " of "
      << restored_model->count() << ", expected " << pin_index + 1;
  EXPECT_EQ(kept, brave_tabs::ResolveSharedPinnedTab(
                      restored_model->GetWebContentsAt(pin_index)));
}

// Growser-gh77: the sidebar hosts every pin at any window height; when they
// do not fit, the pinned block scrolls and the tab strip still draws none.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       HostsEveryPinAtAnyWindowHeight) {
  const gfx::Rect original_bounds =
      browser_view()->GetWidget()->GetWindowBoundsInScreen();
  RunLayout();
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());
  // Growser-gh42: 28 DIP buttons and a 10 DIP gap give the pins a 38 DIP pitch.
  auto* pins = GetSidebarPinnedTabsView();
  EXPECT_EQ(38, pins->GetEntryForTesting(1)->y() -
                    pins->GetEntryForTesting(0)->y());
  ASSERT_TRUE(PinnedTabsScrollView());

  gfx::Rect short_bounds = original_bounds;
  for (int height = original_bounds.height(); height >= 200; height -= 50) {
    short_bounds.set_height(height);
    browser_view()->GetWidget()->SetBounds(short_bounds);
    RunLayout();
    EXPECT_EQ(kPinnedTabCount, HostedBySidebar()) << "height " << height;
    EXPECT_EQ(0, DrawnByTabStrip()) << "height " << height;
    ExpectNoTabLostOrDoubled();
  }

  // Growser-145: and if the window cannot go short enough, pin more. The
  // minimum height belongs to the platform - macOS stops at 405px, where the
  // sidebar is still 324px and holds all three - so on that platform the loop
  // above never runs out of room and the assertions below would test nothing.
  const int pinned = PinTabsUntilTheyScroll();
  EXPECT_TRUE(PinnedTabsScroll());
  EXPECT_EQ(pinned, HostedBySidebar())
      << "a sidebar this short must scroll its pins, not hand them back";
  EXPECT_EQ(0, DrawnByTabStrip());

  browser_view()->GetWidget()->SetBounds(original_bounds);
  RunLayout();

  EXPECT_EQ(pinned, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());
  ExpectNoTabLostOrDoubled();
}

// Growser-gh77: a sidebar with no room left still shows one pin and hosts them
// all. FlexLayout hides a child it sizes to zero, and a hidden pinned block
// handed every pin back to the strip - on Windows at a 220px window, which
// macOS cannot reach (405px minimum), hence squeezing the sidebar directly.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       HostsEveryPinWhenTheSidebarHasNoRoom) {
  RunLayout();
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());
  auto* control = GetSidebarControlView();
  control->SetSize({control->width(), 1});
  control->DeprecatedLayoutImmediately();

  EXPECT_TRUE(PinnedTabsScrollView()->GetVisible());
  EXPECT_EQ(GetSidebarPinnedTabsView()->GetMinimumSize().height(),
            PinnedTabsScrollView()->height());
  EXPECT_EQ(kPinnedTabCount, HostedBySidebar());

  RunLayout();
  EXPECT_EQ(kPinnedTabCount, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());
}

// Growser-182: and the block below them does not move while that happens. It
// used to be the flexible one - FlexLayout serves by increasing order, the
// pinned block had order 2 and the legacy scroll view order 3, so the scroll
// view took whatever was left. A scroll view turns "what is left" into
// scrolling, so a short window slid bookmarks and the gear under their own
// chevrons while every pinned tab stayed exactly where it was.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       TheLegacyBlockNeverGivesWay) {
  SetShowPinnedTabs(true);
  auto* legacy = GetSidebarItemsScrollViewAsView();
  ASSERT_TRUE(legacy);
  const int wanted = legacy->GetPreferredSize().height();
  ASSERT_GT(wanted, 0);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());

  const gfx::Rect original_bounds =
      browser_view()->GetWidget()->GetWindowBoundsInScreen();
  gfx::Rect short_bounds = original_bounds;
  for (int height = original_bounds.height(); height >= 200; height -= 50) {
    short_bounds.set_height(height);
    browser_view()->GetWidget()->SetBounds(short_bounds);
    RunLayout();
    EXPECT_EQ(wanted, legacy->height())
        << "the legacy block shrank at window height " << height
        << ", which is the scrolling this test exists to prevent";
  }

  // Growser-145: the window stops shrinking where the platform says it does
  // (405px on macOS), so make the space run out from the other side.
  // Growser-gh77: the pinned tabs give way by scrolling; all stay hosted.
  const int pinned = PinTabsUntilTheyScroll();
  EXPECT_TRUE(PinnedTabsScroll())
      << "the pinned tabs are what gives way when space runs short, and did not";
  EXPECT_EQ(pinned, HostedBySidebar());
  EXPECT_EQ(wanted, legacy->height())
      << "the legacy block gave way instead, which is the whole defect";
  ExpectNoTabLostOrDoubled();

  browser_view()->GetWidget()->SetBounds(original_bounds);
  RunLayout();
  EXPECT_EQ(wanted, legacy->height());
  EXPECT_EQ(pinned, HostedBySidebar());
}

// Growser-195: the block hands the tabs back when it is hidden, and TAKES THEM
// AGAIN when it returns. The second half was missing, and the owner found it by
// minimizing the window: on restore every pinned tab was drawn twice, once in
// the sidebar and once in the strip, because the count is otherwise recomputed
// only in Layout and a restored window lays nothing out - its bounds never
// changed.
//
// Driven at the view rather than through a real minimize: that would test the
// platform's window server, and on macOS could not be reproduced in a test at
// all. Every way in - minimize, leaving fullscreen, the mouse-over sidebar,
// toggling the sidebar - arrives here, at VisibilityChanged.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest, HiddenAndBackAgain) {
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());
  ExpectNoTabLostOrDoubled();

  auto* pinned = GetSidebarPinnedTabsView();

  // Away: the strip takes every pinned tab back. No layout is asked for -
  // VisibilityChanged has to say so by itself, because a hidden block is not
  // laid out again.
  pinned->SetVisible(false);
  EXPECT_EQ(0, HostedBySidebar())
      << "a hidden block still claims to host tabs the strip is not drawing";

  // And back. Deliberately WITHOUT a layout: that is the whole defect. A
  // restored window lays nothing out - its bounds never changed - so if the
  // count is only recomputed in Layout it stays at zero while these entries
  // are visible, and every pinned tab is drawn twice. An earlier version of
  // this test called RunLayout() here and passed on the broken code, which is
  // worse than no test at all.
  pinned->SetVisible(true);
  EXPECT_EQ(kPinnedTabCount, HostedBySidebar())
      << "the block came back and did not take its tabs with it";

  // And once the window does lay out, the two surfaces still agree.
  RunLayout();
  EXPECT_EQ(kPinnedTabCount, HostedBySidebar());
  ExpectNoTabLostOrDoubled();
}

// Growser-gh77: pins live only in the sidebar, with vertical tabs too - the
// sidebar keeps hosting them and the vertical strip draws none.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       HostsPinsWithVerticalTabs) {
  RunLayout();
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());

  auto* profile = browser()->GetProfile();
  profile->GetPrefs()->SetBoolean(brave_tabs::kVerticalTabsEnabled, true);
  RunLayout();

  EXPECT_EQ(kPinnedTabCount, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());
}

// Growser-gh88: enabling hover restores the pins so the sidebar can host them.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       SwitchingFromNeverToHoverRestoresPins) {
  using ShowOption = SidebarService::ShowSidebarOption;
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());
  auto* service = SidebarServiceFactory::GetForProfile(browser()->GetProfile());
  service->SetSidebarShowOption(ShowOption::kShowNever);
  HideSidebar();
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return tab_model()->IndexOfFirstNonPinnedTab() == 0; }));
  EXPECT_FALSE(GetSidebarContainerView()->IsSidebarVisible());
  EXPECT_EQ(0, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());

  service->SetSidebarShowOption(ShowOption::kShowOnMouseOver);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tab_model()->IndexOfFirstNonPinnedTab() == kPinnedTabCount;
  }));
  ShowSidebar();
  ASSERT_TRUE(GetSidebarContainerView()->IsSidebarVisible());
  RunLayout();
  EXPECT_EQ(kPinnedTabCount, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());
}

class SharedSidebarPinnedTabsBrowserTest : public SidebarPinnedTabsBrowserTest {
 private:
  base::test::ScopedFeatureList shared_pins_{tabs::kBraveSharedPinnedTabs};
};

// Growser-gh88: close the shared pins in every window and save each pin once.
IN_PROC_BROWSER_TEST_F(SharedSidebarPinnedTabsBrowserTest,
                       DisablingSidebarSuspendsSharedPinsInBothWindows) {
  auto* profile = browser()->GetProfile();
  profile->GetPrefs()->SetBoolean(brave_tabs::kSharedPinnedTab, true);
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());
  auto* second = chrome::OpenEmptyWindow(
      profile, /*should_trigger_session_restore=*/false);
  ASSERT_TRUE(second);
  auto* second_model = second->GetTabStripModel();
  ASSERT_TRUE(base::test::RunUntil([&] {
    return second_model->IndexOfFirstNonPinnedTab() == kPinnedTabCount;
  }));

  SidebarServiceFactory::GetForProfile(profile)->SetSidebarShowOption(
      SidebarService::ShowSidebarOption::kShowNever);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tab_model()->IndexOfFirstNonPinnedTab() == 0 &&
           second_model->IndexOfFirstNonPinnedTab() == 0;
  }));
  EXPECT_FALSE(GetSidebarContainerView()->IsSidebarVisible());
  RunLayout();

  EXPECT_EQ(0, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());
  EXPECT_EQ(static_cast<size_t>(kPinnedTabCount),
            profile->GetPrefs()->GetList(kSidebarSuspendedPins).size());
}

// Growser-gh88: temporarily showing the viewport keeps the saved pins suspended.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       ManuallyOpenedSidebarKeepsPinsSuspended) {
  using ShowOption = SidebarService::ShowSidebarOption;
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());
  auto* service = SidebarServiceFactory::GetForProfile(browser()->GetProfile());
  service->SetSidebarShowOption(ShowOption::kShowNever);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return tab_model()->IndexOfFirstNonPinnedTab() == 0; }));
  ASSERT_FALSE(GetSidebarContainerView()->IsSidebarVisible());

  controller()->ToggleSidebarPinning();
  RunLayout();
  EXPECT_TRUE(GetSidebarContainerView()->IsSidebarVisible());
  EXPECT_EQ(ShowOption::kShowNever, service->GetSidebarShowOption());
  EXPECT_EQ(0, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());

  service->SetSidebarShowOption(ShowOption::kShowAlways);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tab_model()->IndexOfFirstNonPinnedTab() == kPinnedTabCount;
  }));
  RunLayout();
  EXPECT_EQ(kPinnedTabCount, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());
}

// Growser-gh88: a newly pinned copy of a suspended page represents another tab.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       RestoringSuspendedPinsKeepsNewIdenticalPin) {
  using ShowOption = SidebarService::ShowSidebarOption;
  auto* profile = browser()->GetProfile();
  profile->GetPrefs()->SetBoolean(brave_tabs::kSharedPinnedTab, false);
  SetShowPinnedTabs(true);
  const GURL url("about:blank#identical-pin");
  auto add_identical_pin = [&] {
    if (!ui_test_utils::NavigateToURLWithDisposition(
            browser(), url, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
            ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP)) {
      return false;
    }
    tab_model()->SetTabPinned(tab_model()->active_index(), true);
    return true;
  };

  ASSERT_TRUE(add_identical_pin());
  auto* service = SidebarServiceFactory::GetForProfile(profile);
  service->SetSidebarShowOption(ShowOption::kShowNever);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return tab_model()->IndexOfFirstNonPinnedTab() == 0; }));

  ASSERT_TRUE(add_identical_pin());
  const auto new_pin = tab_model()->GetActiveTab()->GetHandle();
  ASSERT_EQ(1, tab_model()->IndexOfFirstNonPinnedTab());
  service->SetSidebarShowOption(ShowOption::kShowAlways);
  ASSERT_TRUE(base::test::RunUntil([&] {
    return tab_model()->IndexOfFirstNonPinnedTab() == kPinnedTabCount + 2;
  }));

  ASSERT_TRUE(new_pin.Get());
  EXPECT_TRUE(new_pin.Get()->IsPinned());
  int matches = 0;
  for (int i = 0; i < tab_model()->IndexOfFirstNonPinnedTab(); ++i) {
    auto* home = GetPinnedTabHomeURL(tab_model()->GetWebContentsAt(i));
    if (home && *home == url) {
      ++matches;
    }
  }
  EXPECT_EQ(2, matches);
}

// Growser-gh61: sidebar entries mirror the pinned tabs in tab strip order.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest, EntriesPointAtTheirTabs) {
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());

  auto* view = GetSidebarPinnedTabsView();
  auto* tab_strip = browser_view()->horizontal_tab_strip_for_testing();

  for (int i = 0; i < kPinnedTabCount; i++) {
    Tab* tab = view->GetTabForEntryForTesting(static_cast<size_t>(i));
    ASSERT_TRUE(tab) << "entry " << i;
    EXPECT_EQ(tab_strip->tab_at(i), tab);
    EXPECT_TRUE(tab->data().pinned);
  }

  // Past the end, and past the pinned tabs, there is no tab to ask about.
  EXPECT_FALSE(view->GetTabForEntryForTesting(kPinnedTabCount));
}

// Growser-186: the entry draws the icon the STRIP draws, not the one the page
// declares. brave replaces the new tab page's favicon with the product logo in
// ApplyBraveTabDataOverrides, so a pinned new tab page wore the page's own Leo
// mark in the sidebar while the same tab showed our G in the strip.
//
// What is asserted is the SOURCE, not a picture: the entry's image is the
// tab's favicon. And the precondition is asserted first - that the two sources
// really do differ for this page - because a test that cannot tell them apart
// would pass on the broken code just as loudly.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest, EntryDrawsTheTabsIcon) {
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());

  auto* view = GetSidebarPinnedTabsView();
  tab_model()->ActivateTabAt(0);
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), GURL("chrome://newtab/")));
  RunLayout();

  // Growser-231/#232: ask the MODEL, which is what the entry reads since the
  // #231 fix. Reading the strip's own copy here made the test flaky from the
  // other side: under a parallel run that copy can lag the model by a
  // notification, so the entry was right and the expectation was stale. What
  // is being proved is unchanged - the entry draws the TAB's icon, not the
  // page's declared one - and the precondition below is what keeps that
  // meaningful.
  tabs::TabInterface* tab_interface = tab_model()->GetTabAtIndex(0);
  ASSERT_TRUE(tab_interface);
  const ui::ImageModel from_model =
      tabs::TabData::FromTabInterface(tab_interface).favicon;
  ASSERT_FALSE(from_model.IsEmpty())
      << "the model has no icon for the new tab page, so this test can compare "
         "nothing";

  auto* driver = favicon::ContentFaviconDriver::FromWebContents(
      tab_model()->GetWebContentsAt(0));
  const gfx::Image declared = driver ? driver->GetFavicon() : gfx::Image();
  const gfx::ImageSkia wanted =
      from_model.Rasterize(view->GetColorProvider());
  ASSERT_TRUE(declared.IsEmpty() ||
              !gfx::test::AreImagesEqual(gfx::Image(wanted), declared))
      << "the page declares the same icon the model holds, so this test cannot "
         "tell the two sources apart";

  // Growser-241: two things about this comparison, both measured.
  //
  // Compare ONE scale. gfx::test::AreImagesEqual first demands the same
  // number of representations, and an entry that has been painted on a 150%
  // display has grown a 1.5x rep that a freshly rasterized ImageModel does
  // not have and cannot generate without a source. So on this machine the
  // test failed 3 runs in 30 before a single pixel was looked at, whenever
  // paint happened to land before the assertion - the same picture, judged
  // incomparable. Brave's bots run at 100% and never see it. Both sides are
  // read at 1x, which is the scale the model's icon actually exists at.
  //
  // And wait for the entry rather than reading it at one instant: it learns
  // of an icon change through OnTabChangedAt, the model through its own
  // observer, and there is no order between the two. What is asserted is
  // unchanged: the entry ends up drawing the model's icon, resized, and
  // nothing else - a view drawing the page's declared icon instead still
  // fails here, by timeout.
  auto* entry = static_cast<views::LabelButton*>(EntryAt(0));
  auto entry_draws_wanted = [&]() {
    const gfx::ImageSkia drawn = entry->GetImage(views::Button::STATE_NORMAL);
    if (drawn.isNull()) {
      return false;
    }
    const gfx::ImageSkia expected =
        gfx::ImageSkiaOperations::CreateResizedImage(
            wanted, skia::ImageOperations::RESIZE_BEST, drawn.size());
    return gfx::test::AreBitmapsEqual(drawn.GetRepresentation(1.0f).GetBitmap(),
                                      expected.GetRepresentation(1.0f).GetBitmap());
  };
  EXPECT_TRUE(base::test::RunUntil(entry_draws_wanted))
      << "the sidebar entry never settled on the tab's icon";
}

// Growser-gh61
class SidebarPinFaviconBrowserTest : public SidebarPinnedTabsBrowserTest {
  void SetUpBrowserContextKeyedServices(
      content::BrowserContext* context) override {
    SidebarPinnedTabsBrowserTest::SetUpBrowserContextKeyedServices(context);
    auto* profile = Profile::FromBrowserContext(context);
    ImageFetcherServiceFactory::GetInstance()->SetTestingFactory(
        profile->GetProfileKey(),
        base::BindRepeating(
            [](SimpleFactoryKey*) -> std::unique_ptr<KeyedService> {
              return std::make_unique<PinTestImageFetcherService>();
            }));
  }
};

// Growser-gh61, Growser-gh29
IN_PROC_BROWSER_TEST_F(SidebarPinFaviconBrowserTest,
                       RetriesMissingFaviconAtParentDomainOncePerPinnedHost) {
  SetShowPinnedTabs(false);
  const GURL first_home("https://web.example.com/mail?private=1");
  SetPinnedTabHomeURL(tab_model()->GetWebContentsAt(0), first_home);
  SetPinnedTabHomeURL(tab_model()->GetWebContentsAt(1),
                     GURL("https://web.example.com/calendar"));
  SetPinnedTabHomeURL(tab_model()->GetWebContentsAt(2),
                     GURL("http://localhost/private"));

  SkBitmap bitmap;
  bitmap.allocN32Pixels(32, 32);
  bitmap.eraseColor(SK_ColorMAGENTA);
  auto* service = static_cast<PinTestImageFetcherService*>(
      ImageFetcherServiceFactory::GetForKey(
          browser()->GetProfile()->GetProfileKey()));
  ASSERT_TRUE(service);
  // Growser-gh61: the pinned host goes to our faviconV2 proxy, not to Google.
  // Growser-gh29: a miss for the host is retried once at its parent domain.
  const GURL primary_url =
      brave::GetProxiedFaviconURL(GURL("https://web.example.com/"));
  const GURL fallback_url =
      brave::GetProxiedFaviconURL(GURL("https://example.com/"));
  ASSERT_TRUE(primary_url.is_valid());
  ASSERT_TRUE(fallback_url.is_valid());
  EXPECT_FALSE(primary_url.DomainIs("google.com"));
  EXPECT_FALSE(fallback_url.DomainIs("google.com"));
  testing::InSequence sequence;
  EXPECT_CALL(service->fetcher,
              FetchImageAndData_(primary_url, testing::_, testing::_,
                                 testing::_))
      .WillOnce([](const GURL&, image_fetcher::ImageDataFetcherCallback*,
                   image_fetcher::ImageFetcherCallback* callback,
                   image_fetcher::ImageFetcherParams) {
        std::move(*callback).Run({}, {});
      });
  EXPECT_CALL(service->fetcher,
              FetchImageAndData_(fallback_url, testing::_, testing::_,
                                 testing::_))
      .WillOnce([image = gfx::Image::CreateFrom1xBitmap(bitmap)](
                    const GURL&, image_fetcher::ImageDataFetcherCallback*,
                    image_fetcher::ImageFetcherCallback* callback,
                    image_fetcher::ImageFetcherParams) {
        std::move(*callback).Run(image, {});
      });

  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());
  const auto icon_at = [&](size_t index) {
    return GetSidebarPinnedTabsView()->GetEntryForTesting(index)->GetImage(
        views::Button::STATE_NORMAL);
  };
  const auto color_at = [&](size_t index) {
    const auto icon = icon_at(index);
    return icon.isNull()
               ? SK_ColorTRANSPARENT
               : icon.GetRepresentation(1.0f).GetBitmap().getColor(4, 4);
  };
  ASSERT_TRUE(base::test::RunUntil([&] {
    return color_at(0) == SK_ColorMAGENTA && color_at(1) == SK_ColorMAGENTA;
  }));
  EXPECT_NE(SK_ColorMAGENTA, color_at(2));

  // Growser-gh60
  auto* editor = OpenPinEditorForEntry(0);
  ASSERT_TRUE(editor);
  auto* preview = views::AsViewClass<views::ImageButton>(
      editor->GetContentsView()->GetViewByID(
          SidebarEditPinBubble::kIconButtonId));
  ASSERT_TRUE(preview);
  const auto current_icon = preview->GetImage(views::Button::STATE_NORMAL);
  ASSERT_FALSE(current_icon.isNull());
  EXPECT_EQ(SK_ColorMAGENTA,
            current_icon.GetRepresentation(1.0f).GetBitmap().getColor(4, 4));
  editor->Close();

  SkBitmap custom_bitmap;
  custom_bitmap.allocN32Pixels(32, 32);
  custom_bitmap.eraseColor(SK_ColorGREEN);
  const auto custom_icon =
      gfx::PNGCodec::EncodeBGRASkBitmap(custom_bitmap, false);
  ASSERT_TRUE(custom_icon);
  EditSidebarPin(browser(), tab_model()->GetWebContentsAt(0), u"Mail",
                 first_home, base::Base64Encode(*custom_icon));
  EXPECT_EQ(SK_ColorGREEN, color_at(0));
  EXPECT_EQ(SK_ColorMAGENTA, color_at(1));
}

// Growser-gh61
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       EditingSidebarPinUpdatesLabelAndStartingURL) {
  SetShowPinnedTabs(true);
  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL original_url = embedded_test_server()->GetURL("/title1.html");
  const GURL edited_url = embedded_test_server()->GetURL("/title2.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), original_url,
      ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));

  const auto handle = tab_model()->GetActiveTab()->GetHandle();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  RunLayout();
  const int index = tab_model()->GetIndexOfTab(handle.Get());
  ASSERT_LT(index, HostedBySidebar());
  auto* contents = handle.Get()->GetContents();
  const std::u16string original_title = contents->GetTitle();

  auto* entry = EntryAt(index);
  views::View* handler =
      EventHandlerAt(entry->GetBoundsInScreen().CenterPoint());
  ASSERT_TRUE(handler);
  ASSERT_TRUE(handler == entry || entry->Contains(handler));

  auto* editor = OpenPinEditorForEntry(index);
  ASSERT_TRUE(editor);
  auto* label_field = views::AsViewClass<views::Textfield>(
      editor->GetContentsView()->GetViewByID(
          SidebarEditPinBubble::kLabelFieldId));
  auto* url_field = views::AsViewClass<views::Textfield>(
      editor->GetContentsView()->GetViewByID(
          SidebarEditPinBubble::kURLFieldId));
  ASSERT_TRUE(label_field);
  ASSERT_TRUE(url_field);
  EXPECT_EQ(original_title, label_field->GetText());
  EXPECT_EQ(base::UTF8ToUTF16(original_url.spec()), url_field->GetText());

  const std::u16string edited_label = u"My pinned app";
  label_field->SelectAll(/*reversed=*/false);
  label_field->InsertOrReplaceText(edited_label);
  url_field->SelectAll(/*reversed=*/false);
  url_field->InsertOrReplaceText(base::UTF8ToUTF16(edited_url.spec()));
  auto* dialog = editor->widget_delegate()->AsDialogDelegate();
  ASSERT_TRUE(dialog->IsDialogButtonEnabled(ui::mojom::DialogButton::kOk));
  content::TestNavigationObserver reload(contents);
  dialog->AcceptDialog();
  reload.Wait();
  EXPECT_TRUE(reload.last_navigation_succeeded());
  EXPECT_EQ(edited_url, contents->GetLastCommittedURL());
  EXPECT_EQ(contents, tab_model()->GetActiveWebContents());
  ASSERT_TRUE(GetPinnedTabHomeURL(contents));
  EXPECT_EQ(edited_url, *GetPinnedTabHomeURL(contents));
  ASSERT_TRUE(GetPinnedTabLabel(contents));
  EXPECT_EQ(edited_label, *GetPinnedTabLabel(contents));

  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), original_url));
  const std::u16string updated_label = u"Renamed pinned app";
  EditSidebarPin(browser(), contents, updated_label, edited_url, {});
  EXPECT_FALSE(contents->GetController().GetPendingEntry());
  EXPECT_EQ(original_url, contents->GetLastCommittedURL());

  chrome::CloseTab(browser());
  ASSERT_TRUE(base::test::RunUntil([&] {
    auto* tab = handle.Get();
    return tab && tab->GetContents()->WasDiscarded();
  }));
  auto* discarded_contents = handle.Get()->GetContents();
  ASSERT_TRUE(GetPinnedTabLabel(discarded_contents));
  EXPECT_EQ(updated_label, *GetPinnedTabLabel(discarded_contents));
  content::TestNavigationObserver reopen(discarded_contents);
  tab_model()->ActivateTabAt(tab_model()->GetIndexOfTab(handle.Get()));
  reopen.Wait();
  EXPECT_TRUE(reopen.last_navigation_succeeded());
  EXPECT_EQ(edited_url, reopen.last_navigation_url());
}

// Growser-gh60
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       ImportedIconSurvivesDeletingTheSourceImage) {
  SetShowPinnedTabs(true);
  const GURL home("about:blank#custom-icon");
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), home, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  auto* contents = tab_model()->GetActiveWebContents();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  RunLayout();
  const int index = tab_model()->GetIndexOfWebContents(contents);
  ASSERT_GE(index, 0);
  ASSERT_LT(index, HostedBySidebar());

  base::ScopedAllowBlockingForTesting allow_file_io;
  base::ScopedTempDir directory;
  ASSERT_TRUE(directory.CreateUniqueTempDir());
  const auto path = directory.GetPath().AppendASCII("pin-icon.png");
  SkBitmap bitmap;
  bitmap.allocN32Pixels(16, 16);
  bitmap.eraseColor(SK_ColorMAGENTA);
  const auto png = gfx::PNGCodec::EncodeBGRASkBitmap(bitmap, false);
  ASSERT_TRUE(png);
  ASSERT_TRUE(base::WriteFile(path, *png));

  auto factory = std::make_unique<ui::FakeSelectFileDialog::Factory>();
  auto* picker_factory = factory.get();
  picker_factory->SetOpenCallback(base::DoNothing());
  ui::ScopedSetSelectFileDialogFactory scoped_factory(std::move(factory));
  auto* editor = OpenPinEditorForEntry(index);
  ASSERT_TRUE(editor);
  auto* icon_button = views::AsViewClass<views::ImageButton>(
      editor->GetContentsView()->GetViewByID(
          SidebarEditPinBubble::kIconButtonId));
  ASSERT_TRUE(icon_button);
  auto* dialog = editor->widget_delegate()->AsDialogDelegate();
  ASSERT_TRUE(dialog->IsDialogButtonEnabled(ui::mojom::DialogButton::kOk));

  icon_button->button_controller()->NotifyClick();
  scoped_refptr<ui::FakeSelectFileDialog> picker(
      picker_factory->GetLastDialog());
  ASSERT_TRUE(picker);
  EXPECT_FALSE(dialog->IsDialogButtonEnabled(ui::mojom::DialogButton::kOk));
  picker->CallFileSelectionCanceled();
  picker.reset();
  EXPECT_TRUE(dialog->IsDialogButtonEnabled(ui::mojom::DialogButton::kOk));

  icon_button->button_controller()->NotifyClick();
  picker = picker_factory->GetLastDialog();
  ASSERT_TRUE(picker);
  ASSERT_TRUE(picker->CallFileSelected(path, "png"));
  picker.reset();
  EXPECT_FALSE(dialog->IsDialogButtonEnabled(ui::mojom::DialogButton::kOk));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return dialog->IsDialogButtonEnabled(ui::mojom::DialogButton::kOk);
  }));
  auto* reset_icon = editor->GetContentsView()->GetViewByID(
      SidebarEditPinBubble::kResetIconButtonId);
  ASSERT_TRUE(reset_icon);
  ASSERT_TRUE(reset_icon->GetVisible());
  const auto preview = icon_button->GetImage(views::Button::STATE_NORMAL);
  ASSERT_FALSE(preview.isNull());
  EXPECT_EQ(SK_ColorMAGENTA,
            preview.GetRepresentation(1.0f).GetBitmap().getColor(0, 0));
  ASSERT_TRUE(base::DeleteFile(path));
  dialog->AcceptDialog();

  const auto icon = GetPinnedTabCustomIcon(contents);
  ASSERT_FALSE(icon.isNull());
  EXPECT_EQ(SK_ColorMAGENTA,
            icon.GetRepresentation(1.0f).GetBitmap().getColor(0, 0));
  const auto drawn =
      GetSidebarPinnedTabsView()->GetEntryForTesting(index)->GetImage(
          views::Button::STATE_NORMAL);
  ASSERT_FALSE(drawn.isNull());
  EXPECT_EQ(SK_ColorMAGENTA,
            drawn.GetRepresentation(1.0f).GetBitmap().getColor(0, 0));
  const std::string appearance = SerializePinnedTabAppearance(contents);
  ASSERT_FALSE(appearance.empty());
  ASSERT_TRUE(base::test::RunUntil([&] {
    const auto saved = PinnedTabCodec::ReadPinnedTabs(browser()->GetProfile());
    return std::ranges::any_of(saved, [&](const auto& pin) {
      return pin.url == home && pin.sidebar_pin_appearance == appearance;
    });
  }));

  editor = OpenPinEditorForEntry(index);
  ASSERT_TRUE(editor);
  icon_button = views::AsViewClass<views::ImageButton>(
      editor->GetContentsView()->GetViewByID(
          SidebarEditPinBubble::kIconButtonId));
  ASSERT_TRUE(icon_button);
  const auto reopened = icon_button->GetImage(views::Button::STATE_NORMAL);
  ASSERT_FALSE(reopened.isNull());
  EXPECT_EQ(SK_ColorMAGENTA,
            reopened.GetRepresentation(1.0f).GetBitmap().getColor(0, 0));
}

// Growser-gh61
// Growser-gh92
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       SplitViewHintAppearsOnlyWhenEditingExistingSidebarPin) {
  SetShowPinnedTabs(true);
  ASSERT_GT(HostedBySidebar(), 0);
  const auto hint = l10n_util::GetStringUTF16(IDS_SIDEBAR_PIN_SPLIT_VIEW_HINT);
  const auto has_visible_hint = [&](views::Widget& editor) {
    const auto* label_field = editor.GetContentsView()->GetViewByID(
        SidebarEditPinBubble::kLabelFieldId);
    EXPECT_TRUE(label_field);
    return label_field &&
           std::ranges::any_of(label_field->parent()->children(),
                               [&](const views::View* child) {
                                 const auto* label =
                                     views::AsViewClass<views::Label>(child);
                                 return label && label->GetVisible() &&
                                        label->GetText() == hint;
                               });
  };

  auto* edit_pin = OpenPinEditorForEntry(0);
  ASSERT_TRUE(edit_pin);
  EXPECT_TRUE(has_visible_hint(*edit_pin));
  edit_pin->CloseNow();

  auto* add_pin = GetSidebarPinnedTabsView()->GetAddPinButtonForTesting();
  ASSERT_TRUE(add_pin);
  auto* create_pin =
      ShowPinEditor([&] { add_pin->button_controller()->NotifyClick(); });
  ASSERT_TRUE(create_pin);
  EXPECT_FALSE(has_visible_hint(*create_pin));
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       RemovingSidebarPinLeavesTheNormalTabOpen) {
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());
  const int old_count = tab_model()->count();
  auto* initial_tab = tab_model()->GetTabAtIndex(0);
  auto* initial_contents = initial_tab->GetContents();
  const auto handle = initial_tab->GetHandle();
  EditSidebarPin(browser(), initial_contents, u"Custom pin",
                 GURL(url::kAboutBlankURL), {});

  auto* editor = OpenPinEditorForEntry(0);
  ASSERT_TRUE(editor);
  auto* remove = views::AsViewClass<views::LabelButton>(
      editor->GetContentsView()->GetViewByID(
          SidebarEditPinBubble::kRemoveButtonId));
  ASSERT_TRUE(remove);
  remove->button_controller()->NotifyClick();
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return handle.Get() && !handle.Get()->IsPinned(); }));
  RunLayout();

  EXPECT_EQ(initial_contents, handle.Get()->GetContents());
  EXPECT_EQ(old_count, tab_model()->count());
  EXPECT_FALSE(GetPinnedTabHomeURL(initial_contents));
  EXPECT_FALSE(GetPinnedTabLabel(initial_contents));
  EXPECT_EQ(kPinnedTabCount - 1, tab_model()->IndexOfFirstNonPinnedTab());
  EXPECT_EQ(kPinnedTabCount - 1, HostedBySidebar());
  EXPECT_EQ(0, DrawnByTabStrip());
  base::RunLoop().RunUntilIdle();
  EXPECT_EQ(static_cast<size_t>(kPinnedTabCount - 1),
            PinnedTabCodec::ReadPinnedTabs(browser()->GetProfile()).size());
}

// Growser-gh61
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       AddPinButtonCreatesPinWhenSidebarHasNoPins) {
  SetShowPinnedTabs(true);
  for (int i = 0; i < kPinnedTabCount; ++i) {
    tab_model()->SetTabPinned(0, false);
  }
  ASSERT_EQ(0, tab_model()->IndexOfFirstNonPinnedTab());
  RunLayout();
  ASSERT_EQ(0, HostedBySidebar());
  auto* add_button = GetSidebarPinnedTabsView()->GetAddPinButtonForTesting();
  ASSERT_TRUE(add_button);
  ASSERT_TRUE(add_button->GetVisible());

  auto* editor =
      ShowPinEditor([&] { add_button->button_controller()->NotifyClick(); });
  ASSERT_TRUE(editor);
  auto* label_field = views::AsViewClass<views::Textfield>(
      editor->GetContentsView()->GetViewByID(
          SidebarEditPinBubble::kLabelFieldId));
  auto* url_field = views::AsViewClass<views::Textfield>(
      editor->GetContentsView()->GetViewByID(
          SidebarEditPinBubble::kURLFieldId));
  ASSERT_TRUE(label_field);
  ASSERT_TRUE(url_field);
  EXPECT_TRUE(label_field->GetText().empty());
  EXPECT_TRUE(url_field->GetText().empty());
  auto* dialog = editor->widget_delegate()->AsDialogDelegate();
  EXPECT_FALSE(dialog->IsDialogButtonEnabled(ui::mojom::DialogButton::kOk));

  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL home = embedded_test_server()->GetURL("/title1.html");
  const std::u16string label = u"Added app pin";
  label_field->InsertOrReplaceText(label);
  url_field->InsertOrReplaceText(base::UTF8ToUTF16(home.spec()));
  const int old_count = tab_model()->count();
  ASSERT_TRUE(dialog->IsDialogButtonEnabled(ui::mojom::DialogButton::kOk));
  dialog->AcceptDialog();

  ASSERT_TRUE(base::test::RunUntil(
      [&] { return tab_model()->IndexOfFirstNonPinnedTab() == 1; }));
  RunLayout();
  EXPECT_EQ(old_count + 1, tab_model()->count());
  EXPECT_EQ(1, HostedBySidebar());
  auto* created = tab_model()->GetWebContentsAt(0);
  EXPECT_EQ(created, tab_model()->GetActiveWebContents());
  ASSERT_TRUE(GetPinnedTabHomeURL(created));
  EXPECT_EQ(home, *GetPinnedTabHomeURL(created));
  ASSERT_TRUE(GetPinnedTabLabel(created));
  EXPECT_EQ(label, *GetPinnedTabLabel(created));
}

// Growser-165
// Dragging an entry inside the sidebar reorders the pinned tabs. What is
// asserted is the MODEL, not the views: entry i mirrors model index i, so the
// entries stay exactly where they are and redraw with the tab that is now at
// their index. Watching a view move would be watching the wrong thing.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest, DragReordersPinnedTabs) {
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());

  const std::vector<content::WebContents*> before = PinnedContents();
  ASSERT_EQ(3u, before.size());

  views::View* handler =
      EventHandlerAt(EntryAt(2)->GetBoundsInScreen().CenterPoint());
  ASSERT_EQ(EntryAt(2), handler)
      << "the press would go to "
      << (handler ? handler->GetClassName() : "nothing");

  bool recognised = false;
  DragEntryTo(2, GapAbove(0), &recognised);
  EXPECT_TRUE(recognised) << "the block never saw the gesture become a drag";

  EXPECT_EQ(before[2], tab_model()->GetWebContentsAt(0));
  EXPECT_EQ(before[0], tab_model()->GetWebContentsAt(1));
  EXPECT_EQ(before[1], tab_model()->GetWebContentsAt(2));
  EXPECT_EQ(kPinnedTabCount, tab_model()->IndexOfFirstNonPinnedTab())
      << "the drag must not unpin anything";
  ExpectNoTabLostOrDoubled();
}

// Dropping an entry back where it started is not a move. Worth its own test
// because the indicator index and the target index are not the same number,
// and getting that wrong shifts every drop by one. The gesture goes away and
// comes back so that it is unmistakably a drag by the time it is released.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       DragToItsOwnPlaceChangesNothing) {
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());

  const std::vector<content::WebContents*> before = PinnedContents();

  bool recognised = false;
  DragEntryThrough(1, {GapAbove(0), GapAbove(1)}, &recognised);
  ASSERT_TRUE(recognised);

  EXPECT_EQ(before, PinnedContents());
  ExpectNoTabLostOrDoubled();
}

// A press and release that never became a drag is still a click, and a click
// still activates the tab. The drag code sits on the same three events, so
// this is the thing it can break without breaking anything else.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest, AClickIsStillAClick) {
  SetShowPinnedTabs(true);
  ASSERT_GT(HostedBySidebar(), 1);  // Growser-gh92

  const std::vector<content::WebContents*> before = PinnedContents();
  // Growser-gh92
  const int regular_index = tab_model()->IndexOfFirstNonPinnedTab();
  ASSERT_TRUE(tab_model()->ContainsIndex(regular_index));
  tab_model()->ActivateTabAt(regular_index);
  RunLayout();
  const int clicked_index = HostedBySidebar() - 1;

  // That a real click would land here, rather than on something covering the
  // entry, is the half this test cannot drive itself.
  const gfx::Point center_in_screen =
      EntryAt(clicked_index)->GetBoundsInScreen().CenterPoint();  // Growser-gh92
  views::View* handler = EventHandlerAt(center_in_screen);
  ASSERT_EQ(EntryAt(clicked_index), handler)  // Growser-gh92
      << "a click on the entry would go to "
      << (handler ? handler->GetClassName() : "nothing");

  views::View* entry = EntryAt(clicked_index);  // Growser-gh92
  const gfx::Point center = entry->GetLocalBounds().CenterPoint();
  entry->OnMousePressed(MouseEventAt(ui::EventType::kMousePressed, center));
  // Growser-gh92
  EXPECT_EQ(
      views::Button::STATE_PRESSED,
      GetSidebarPinnedTabsView()->GetEntryForTesting(clicked_index)->GetState())
      << "the press did not put the entry's button in its pressed state";
  entry->OnMouseReleased(MouseEventAt(ui::EventType::kMouseReleased, center));
  RunLayout();

  EXPECT_EQ(clicked_index, tab_model()->active_index());  // Growser-gh92
  EXPECT_EQ(before, PinnedContents()) << "a click must not reorder anything";
  // Growser-gh92
  EXPECT_FALSE(GetBraveMultiContentsView()->IsInSplitView());
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       OptionClickSidebarPinOpensSplitOnLeft) {
  browser()->GetProfile()->GetPrefs()->SetBoolean(prefs::kPinSplitTabButton,
                                                  false);
  SetShowPinnedTabs(true);
  auto* split_button = GetSplitToolbarButton();
  ASSERT_TRUE(split_button);
  EXPECT_FALSE(split_button->GetVisible());

  const int hosted_count = HostedBySidebar();
  ASSERT_GT(hosted_count, 0);
  const int regular_index = tab_model()->IndexOfFirstNonPinnedTab();
  ASSERT_TRUE(tab_model()->ContainsIndex(regular_index));
  tab_model()->ActivateTabAt(regular_index);
  const int tab_count = tab_model()->count();
  const auto pin = tab_model()->GetTabAtIndex(0)->GetHandle();
  const auto regular = tab_model()->GetActiveTab()->GetHandle();
  auto* pin_contents = pin.Get()->GetContents();
  auto* regular_contents = regular.Get()->GetContents();

  OptionClick(EntryAt(0));

  ExpectSplitOrder(pin_contents, regular_contents);
  EXPECT_TRUE(split_button->GetVisible());
  EXPECT_EQ(gfx::Size(16, 16),
            split_button->GetImage(views::Button::STATE_NORMAL).size());
  ASSERT_EQ(tab_count, tab_model()->count());
  EXPECT_EQ(regular.Get(), tab_model()->GetActiveTab());
  ASSERT_EQ(pin.Get(), tab_model()->GetTabAtIndex(0));
  ASSERT_EQ(regular.Get(), tab_model()->GetTabAtIndex(regular_index));
  EXPECT_TRUE(pin.Get()->IsPinned());
  EXPECT_FALSE(regular.Get()->IsPinned());
  EXPECT_EQ(hosted_count, HostedBySidebar());

  tab_model()->ActivateTabAt(0);
  base::RunLoop().RunUntilIdle();
  RunLayout();
  EXPECT_EQ(pin.Get(), tab_model()->GetActiveTab());
  ExpectSplitOrder(pin_contents, regular_contents);
  EXPECT_TRUE(split_button->GetVisible());

  auto* strip = browser_view()->horizontal_tab_strip_for_testing();
  OptionClick(strip->tab_at(regular_index));

  EXPECT_FALSE(GetBraveMultiContentsView()->IsInSplitView());
  EXPECT_FALSE(split_button->GetVisible());
  ASSERT_EQ(tab_count, tab_model()->count());
  ASSERT_EQ(pin.Get(), tab_model()->GetTabAtIndex(0));
  ASSERT_EQ(regular.Get(), tab_model()->GetTabAtIndex(regular_index));
  EXPECT_EQ(pin_contents, pin.Get()->GetContents());
  EXPECT_EQ(regular_contents, regular.Get()->GetContents());
  EXPECT_TRUE(pin.Get()->IsPinned());
  EXPECT_FALSE(regular.Get()->IsPinned());
  EXPECT_EQ(hosted_count, HostedBySidebar());
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       OptionClickNonAdjacentPinsKeepsSidebarOrder) {
  browser()->GetProfile()->GetPrefs()->SetBoolean(prefs::kPinSplitTabButton,
                                                  false);
  SetShowPinnedTabs(true);
  const int hosted_count = HostedBySidebar();
  ASSERT_GT(hosted_count, 0);
  const auto before = PinnedContents();
  ASSERT_EQ(kPinnedTabCount, static_cast<int>(before.size()));
  const int tab_count = tab_model()->count();
  constexpr int third_pin_index = 2;

  tab_model()->ActivateTabAt(third_pin_index);
  RunLayout();
  OptionClick(EntryAt(0));

  ExpectSplitOrder(before[0], before[third_pin_index]);
  ASSERT_EQ(before, PinnedContents());
  EXPECT_EQ(before[third_pin_index], tab_model()->GetActiveWebContents());
  EXPECT_FALSE(tab_model()->GetTabAtIndex(0)->IsSplit());
  EXPECT_FALSE(tab_model()->GetTabAtIndex(third_pin_index)->IsSplit());

  auto* split_button = GetSplitToolbarButton();
  ASSERT_TRUE(split_button);
  SelectSplitToolbarMenuItem(split_button, /*index=*/0);  // Swap views.
  ExpectSplitOrder(before[third_pin_index], before[0]);
  EXPECT_EQ(before, PinnedContents());

  SelectSplitToolbarMenuItem(split_button, /*index=*/1);  // Separate views.
  EXPECT_FALSE(GetBraveMultiContentsView()->IsInSplitView());
  EXPECT_EQ(before, PinnedContents());
  EXPECT_EQ(tab_count, tab_model()->count());
  EXPECT_EQ(hosted_count, HostedBySidebar());
  EXPECT_EQ(before[third_pin_index], tab_model()->GetActiveWebContents());
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       OptionClickEarlierRegularTabOpensSplitOnLeft) {
  ExpectRegularTabSplit(/*click_left_tab=*/true);
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       OptionClickLaterRegularTabOpensSplitOnRight) {
  ExpectRegularTabSplit(/*click_left_tab=*/false);
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       OptionClickUnrelatedTabActivatesItFromNativeSplit) {
  const int first = tab_model()->IndexOfFirstNonPinnedTab();
  ASSERT_TRUE(tab_model()->ContainsIndex(first));
  for (int i = 0; i < 2; ++i) {
    chrome::AddTabAt(browser(), GURL(url::kAboutBlankURL), -1, false);
  }
  const int last = tab_model()->count() - 1;
  ASSERT_GT(last, first + 1);
  auto* original = tab_model()->GetTabAtIndex(first);
  auto* partner = tab_model()->GetTabAtIndex(first + 1);
  auto* unrelated = tab_model()->GetTabAtIndex(last);
  tab_model()->ActivateTabAt(first);
  RunLayout();
  auto* strip = browser_view()->horizontal_tab_strip_for_testing();

  OptionClick(strip->tab_at(first + 1));
  const auto original_split = original->GetSplit();
  ASSERT_TRUE(original_split.has_value());
  ASSERT_EQ(original_split, partner->GetSplit());
  ExpectSplitOrder(original->GetContents(), partner->GetContents());

  OptionClick(strip->tab_at(tab_model()->GetIndexOfTab(unrelated)));
  EXPECT_EQ(unrelated, tab_model()->GetActiveTab());
  EXPECT_FALSE(GetBraveMultiContentsView()->IsInSplitView());
  EXPECT_EQ(original_split, original->GetSplit());
  EXPECT_EQ(original_split, partner->GetSplit());
  EXPECT_FALSE(unrelated->GetSplit().has_value());
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       OptionClickReleasedWithoutModifierActivatesTab) {
  const int first = tab_model()->IndexOfFirstNonPinnedTab();
  ASSERT_TRUE(tab_model()->ContainsIndex(first));
  chrome::AddTabAt(browser(), GURL(url::kAboutBlankURL), -1, false);
  const int last = tab_model()->count() - 1;
  auto* target = tab_model()->GetTabAtIndex(last);
  tab_model()->ActivateTabAt(first);
  RunLayout();
  auto* tab = browser_view()->horizontal_tab_strip_for_testing()->tab_at(last);
  const auto center = tab->GetLocalBounds().CenterPoint();

  ASSERT_TRUE(tab->OnMousePressed(
      MouseEventAt(ui::EventType::kMousePressed, center, ui::EF_ALT_DOWN)));
  EXPECT_EQ(first, tab_model()->active_index());
  tab->OnMouseReleased(MouseEventAt(ui::EventType::kMouseReleased, center));
  base::RunLoop().RunUntilIdle();

  EXPECT_EQ(target, tab_model()->GetActiveTab());
  EXPECT_FALSE(target->GetSplit().has_value());
  EXPECT_FALSE(GetBraveMultiContentsView()->IsInSplitView());
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       OptionClickDiscardedPinReopensItsHomeInMixedSplit) {
  SetShowPinnedTabs(true);
  ASSERT_GT(HostedBySidebar(), 0);
  ASSERT_TRUE(embedded_test_server()->Start());

  const int tab_count = tab_model()->count();
  const auto pin = tab_model()->GetTabAtIndex(0)->GetHandle();
  auto* contents = pin.Get()->GetContents();
  const auto home = embedded_test_server()->GetURL("/title1.html");
  const auto visited = embedded_test_server()->GetURL("/title2.html");
  ASSERT_TRUE(content::NavigateToURL(contents, home));
  SetPinnedTabHomeURL(contents, home);
  ASSERT_TRUE(content::NavigateToURL(contents, visited));
  tab_model()->ActivateTabAt(0);
  chrome::CloseTab(browser());
  ASSERT_TRUE(base::test::RunUntil([&] {
    auto* tab = pin.Get();
    return tab && tab->GetContents()->WasDiscarded();
  }));

  const int regular_index = tab_model()->IndexOfFirstNonPinnedTab();
  ASSERT_TRUE(tab_model()->ContainsIndex(regular_index));
  tab_model()->ActivateTabAt(regular_index);
  auto* regular = tab_model()->GetActiveWebContents();
  OptionClick(EntryAt(0));
  ASSERT_TRUE(base::test::RunUntil([&] {
    auto* tab = pin.Get();
    return tab && tab->GetContents()->GetLastCommittedURL() == home &&
           !tab->GetContents()->IsLoading();
  }));
  ASSERT_EQ(pin.Get(), tab_model()->GetTabAtIndex(0));
  EXPECT_TRUE(pin.Get()->IsPinned());
  EXPECT_FALSE(tab_model()->IsTabPinned(regular_index));
  EXPECT_EQ(tab_count, tab_model()->count());
  EXPECT_EQ(regular, tab_model()->GetActiveWebContents());
  ExpectSplitOrder(pin.Get()->GetContents(), regular);
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       OptionClickRegularTabReplacesMixedSplitWithNativeSplit) {
  SetShowPinnedTabs(true);
  const int hosted_count = HostedBySidebar();
  ASSERT_GT(hosted_count, 0);
  const int regular_index = tab_model()->IndexOfFirstNonPinnedTab();
  ASSERT_TRUE(tab_model()->ContainsIndex(regular_index));
  chrome::AddTabAt(browser(), GURL(url::kAboutBlankURL), -1, false);
  const int tab_count = tab_model()->count();
  const int target_index = tab_count - 1;

  tab_model()->ActivateTabAt(regular_index);
  const auto pin = tab_model()->GetTabAtIndex(0)->GetHandle();
  auto* pin_contents = pin.Get()->GetContents();
  auto* regular = tab_model()->GetActiveTab();
  auto* target = tab_model()->GetTabAtIndex(target_index);
  OptionClick(EntryAt(0));
  ExpectSplitOrder(pin_contents, regular->GetContents());
  ASSERT_EQ(regular, tab_model()->GetActiveTab());

  auto* strip = browser_view()->horizontal_tab_strip_for_testing();
  OptionClick(strip->tab_at(target_index));

  ExpectSplitOrder(regular->GetContents(), target->GetContents());
  ASSERT_TRUE(regular->GetSplit().has_value());
  EXPECT_EQ(regular->GetSplit(), target->GetSplit());
  EXPECT_EQ(regular, tab_model()->GetActiveTab());
  EXPECT_EQ(tab_count, tab_model()->count());
  EXPECT_EQ(hosted_count, HostedBySidebar());
  ASSERT_EQ(pin.Get(), tab_model()->GetTabAtIndex(0));
  EXPECT_EQ(pin_contents, pin.Get()->GetContents());
  EXPECT_TRUE(pin.Get()->IsPinned());
  EXPECT_FALSE(pin.Get()->GetSplit().has_value());
  EXPECT_FALSE(regular->IsPinned());
  EXPECT_FALSE(target->IsPinned());
  EXPECT_FALSE(
      GetBraveMultiContentsView()->GetContentsContainerViewFor(pin_contents));
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       MixedSplitSeparatesOnTabFullscreen) {
  SetShowPinnedTabs(true);
  ASSERT_GT(HostedBySidebar(), 0);
  ASSERT_TRUE(embedded_test_server()->Start());
  const int regular_index = tab_model()->IndexOfFirstNonPinnedTab();
  ASSERT_TRUE(tab_model()->ContainsIndex(regular_index));
  tab_model()->ActivateTabAt(regular_index);
  auto* regular = tab_model()->GetActiveWebContents();
  ASSERT_TRUE(content::NavigateToURL(
      regular, embedded_test_server()->GetURL("/title1.html")));
  auto* pin = tab_model()->GetWebContentsAt(0);
  const int tab_count = tab_model()->count();
  OptionClick(EntryAt(0));
  ExpectSplitOrder(pin, regular);

  ui_test_utils::FullscreenWaiter enter(browser(), {.tab_fullscreen = true});
  ASSERT_TRUE(
      content::ExecJs(regular, "document.documentElement.requestFullscreen()"));
  enter.Wait();
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return !GetBraveMultiContentsView()->IsInSplitView(); }));

  ui_test_utils::FullscreenWaiter exit(browser(), {.tab_fullscreen = false});
  ASSERT_TRUE(content::ExecJs(regular, "document.exitFullscreen()"));
  exit.Wait();
  RunLayout();
  EXPECT_FALSE(GetBraveMultiContentsView()->IsInSplitView());
  EXPECT_EQ(tab_count, tab_model()->count());
  EXPECT_EQ(pin, tab_model()->GetWebContentsAt(0));
  EXPECT_TRUE(tab_model()->IsTabPinned(0));
  EXPECT_EQ(regular, tab_model()->GetActiveWebContents());
  EXPECT_FALSE(tab_model()->IsTabPinned(regular_index));
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       OptionClickMixedSplitCanSwapAndSeparateFromToolbar) {
  browser()->GetProfile()->GetPrefs()->SetBoolean(prefs::kPinSplitTabButton,
                                                  false);
  SetShowPinnedTabs(true);
  ASSERT_GT(HostedBySidebar(), 0);
  const int regular_index = tab_model()->IndexOfFirstNonPinnedTab();
  ASSERT_TRUE(tab_model()->ContainsIndex(regular_index));
  chrome::AddTabAt(browser(), GURL(url::kAboutBlankURL), -1, false);
  const int tab_count = tab_model()->count();
  const int unrelated_index = tab_count - 1;

  tab_model()->ActivateTabAt(regular_index);
  auto* pin = tab_model()->GetWebContentsAt(0);
  auto* regular = tab_model()->GetActiveWebContents();
  auto* unrelated = tab_model()->GetWebContentsAt(unrelated_index);
  auto* split_button = GetSplitToolbarButton();
  ASSERT_TRUE(split_button);
  OptionClick(EntryAt(0));
  ExpectSplitOrder(pin, regular);

  auto* split_view = GetBraveMultiContentsView();
  auto* left_pane = split_view->GetContentsContainerViewFor(pin);
  ASSERT_TRUE(left_pane);
  const int initial_left_width = left_pane->width();
  split_view->OnResize(40, /*done_resizing=*/true);
  RunLayout();
  EXPECT_GT(left_pane->width(), initial_left_width);
  EXPECT_LT(left_pane->width(), split_view->width());

  SelectSplitToolbarMenuItem(split_button, /*index=*/0);  // Swap views.
  ExpectSplitOrder(regular, pin);
  EXPECT_EQ(regular, tab_model()->GetActiveWebContents());

  SelectSplitToolbarMenuItem(split_button, /*index=*/1);  // Separate views.
  EXPECT_FALSE(GetBraveMultiContentsView()->IsInSplitView());
  EXPECT_FALSE(split_button->GetVisible());
  ASSERT_EQ(tab_count, tab_model()->count());
  EXPECT_EQ(pin, tab_model()->GetWebContentsAt(0));
  EXPECT_EQ(regular, tab_model()->GetActiveWebContents());

  OptionClick(EntryAt(0));
  ExpectSplitOrder(pin, regular);
  tab_model()->ActivateTabAt(unrelated_index);
  RunLayout();
  EXPECT_FALSE(GetBraveMultiContentsView()->IsInSplitView());
  EXPECT_FALSE(split_button->GetVisible());
  EXPECT_EQ(unrelated, tab_model()->GetActiveWebContents());
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       CloseSplitPinFromMiniToolbarDiscardsOnlyThatPin) {
  ExpectClosingSplitPinDiscardsOnlyIt(/*close_from_mini_toolbar=*/true,
                                      /*pinned_partner=*/true);
}

class InPlaceDiscardSidebarPinnedTabsBrowserTest
    : public SidebarPinnedTabsBrowserTest {
 private:
  base::test::ScopedFeatureList feature_list_{::features::kWebContentsDiscard};
};

IN_PROC_BROWSER_TEST_F(InPlaceDiscardSidebarPinnedTabsBrowserTest,
                       CloseSplitPinFromMiniToolbarDiscardsOnlyThatPin) {
  ExpectClosingSplitPinDiscardsOnlyIt(/*close_from_mini_toolbar=*/true,
                                      /*pinned_partner=*/true);
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       CloseActiveSplitPinDiscardsOnlyThatPin) {
  ExpectClosingSplitPinDiscardsOnlyIt(/*close_from_mini_toolbar=*/false,
                                      /*pinned_partner=*/true);
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       CloseActiveSplitPinKeepsSelectedPartner) {
  ExpectClosingSplitPinDiscardsOnlyIt(/*close_from_mini_toolbar=*/false,
                                      /*pinned_partner=*/true,
                                      /*preselect_pair=*/true);
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       CloseMixedSplitPinFromMiniToolbarKeepsRegularPartner) {
  ExpectClosingSplitPinDiscardsOnlyIt(/*close_from_mini_toolbar=*/true,
                                      /*pinned_partner=*/false);
}

IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       CloseActiveMixedSplitPinKeepsRegularPartner) {
  ExpectClosingSplitPinDiscardsOnlyIt(/*close_from_mini_toolbar=*/false,
                                      /*pinned_partner=*/false);
}

// Brave's own sidebar buttons take no part in this: an entry dragged out of
// the pinned block and dropped on them does nothing at all. The block reaches
// exactly as far as the entries it shows, so there is no gap out there to fall
// into - and because the gesture did become a drag, the release must not be
// treated as a click on the entry either.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       DraggingOntoTheLegacyButtonsDoesNothing) {
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());

  const std::vector<content::WebContents*> before = PinnedContents();

  // Well below the last entry, where Brave's own buttons live.
  const gfx::Rect last = EntryAt(kPinnedTabCount - 1)->bounds();
  bool recognised = false;
  DragEntryTo(0, gfx::Point(last.CenterPoint().x(), last.bottom() + 60),
              &recognised);
  ASSERT_TRUE(recognised);

  EXPECT_EQ(before, PinnedContents());
  ExpectNoTabLostOrDoubled();
}

// A gesture that became a drag is not a click, even when it is released back
// over the entry it started on. Without that, reordering a pinned tab and
// changing your mind would also switch to it - and the suppression lives in
// IsTriggerableEvent(), which nothing else here would exercise, because every
// other drag ends somewhere the button would not have fired anyway.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsBrowserTest,
                       ADragThatReturnsHomeIsNotAClick) {
  SetShowPinnedTabs(true);
  ASSERT_EQ(kPinnedTabCount, HostedBySidebar());

  const std::vector<content::WebContents*> before = PinnedContents();
  const int active_before = tab_model()->active_index();
  ASSERT_NE(2, active_before);

  const gfx::Rect entry = EntryAt(2)->bounds();
  bool recognised = false;
  DragEntryThrough(2, {GapAbove(0), entry.CenterPoint()}, &recognised);
  ASSERT_TRUE(recognised);

  EXPECT_EQ(active_before, tab_model()->active_index())
      << "a drag released over its own entry must not count as a click";
  EXPECT_EQ(before, PinnedContents());
  ExpectNoTabLostOrDoubled();
}


// Growser-148
// Containers are behind a feature, and the accent is gated on it - so this
// lives in its own fixture rather than turning the feature on for every test
// above.
class SidebarPinnedTabsContainerBrowserTest
    : public SidebarPinnedTabsBrowserTest {
 public:
  SidebarPinnedTabsContainerBrowserTest() {
    feature_list_.InitAndEnableFeature(containers::features::kContainers);
  }

 private:
  base::test::ScopedFeatureList feature_list_;
};

namespace {

// Growser-gh15: create the named Container through Brave's settings handler.
std::string AddPinTestContainer(Profile *profile,
                                std::string_view name = "Pin test account",
                                SkColor color = SK_ColorBLUE) {
  containers::ContainersSettingsHandler settings(profile->GetPrefs());
  base::test::TestFuture<
      std::optional<containers::mojom::ContainerOperationError>>
      result;
  settings.AddContainer(
      containers::MakeContainer("", std::string(name),
                                containers::mojom::Icon::kDefault, color),
      result.GetCallback());
  EXPECT_EQ(std::nullopt, result.Get());

  base::test::TestFuture<std::vector<containers::mojom::ContainerPtr>> list;
  settings.GetContainers(list.GetCallback());
  const auto &containers = list.Get();
  const auto entry =
      std::ranges::find(containers, name, &containers::mojom::Container::name);
  return entry == containers.end() ? std::string() : (*entry)->id;
}

// Growser-gh15
bool PinHasLoaded(tabs::TabHandle handle, const content::WebContents *previous,
                  const GURL &url) {
  const auto *tab = handle.Get();
  if (!tab) {
    return false;
  }
  auto *contents = tab->GetContents();
  return contents != previous && !contents->IsLoading() &&
         contents->GetPrimaryMainFrame()->GetLastCommittedURL() == url;
}

} // namespace

// Growser-gh15
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsContainerBrowserTest,
                       SelectsExistingContainerAndReloadsSidebarPin) {
  auto *profile = browser()->GetProfile();
  containers::SetContainersEnabled(true, profile->GetPrefs());
  const std::string container_id = AddPinTestContainer(profile);
  ASSERT_FALSE(container_id.empty());
  SetShowPinnedTabs(true);
  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL home = embedded_test_server()->GetURL("/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), home, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));

  const auto handle = tab_model()->GetActiveTab()->GetHandle();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  RunLayout();
  const int index = tab_model()->GetIndexOfTab(handle.Get());
  const int count = tab_model()->count();
  ASSERT_LT(index, HostedBySidebar());
  auto *initial = handle.Get()->GetContents();
  ASSERT_TRUE(content::ExecJs(initial, "document.cookie = 'session=default'"));

  auto select = [&](bool use_container) {
    auto *previous = handle.Get()->GetContents();
    auto *editor = OpenPinEditorForEntry(index);
    if (!editor) {
      return false;
    }
    auto *selector = views::AsViewClass<views::Combobox>(
        editor->GetContentsView()->GetViewByID(
            SidebarEditPinBubble::kContainerSelectorId));
    if (!selector) {
      return false;
    }
    const auto tooltip = selector->GetTooltipTextAndAccessibleName();
    EXPECT_FALSE(tooltip.empty());
    const auto expect_tooltip = [&](views::View* view) {
      gfx::Point point = view->GetLocalBounds().CenterPoint();
      auto* handler = view->GetTooltipHandlerForPoint(point);
      ASSERT_TRUE(handler);
      views::View::ConvertPointToTarget(view, handler, &point);
      EXPECT_EQ(tooltip, handler->GetRenderedTooltipText(point));
    };
    expect_tooltip(selector);
    const auto& fields = selector->parent()->children();
    // Growser-gh77: by resource, so a localized test machine finds it too.
    const auto partition_text =
        l10n_util::GetStringUTF16(IDS_SIDEBAR_EDIT_PIN_CONTAINER);
    const auto partition_label = std::ranges::find_if(
        fields, [&](views::View* child) {
          auto* label = views::AsViewClass<views::Label>(child);
          return label && label->GetText() == partition_text;
        });
    EXPECT_NE(partition_label, fields.end());
    if (partition_label != fields.end()) {
      expect_tooltip(*partition_label);
    }
    const auto *model = selector->GetModel();
    size_t index_of_container = 1;
    while (index_of_container < model->GetItemCount() &&
           model->GetItemAt(index_of_container) != u"Pin test account") {
      ++index_of_container;
    }
    if (index_of_container == model->GetItemCount()) {
      return false;
    }
    EXPECT_EQ(use_container ? 0u : index_of_container,
              selector->GetSelectedIndex());
    const auto editor_ref = editor->GetWeakPtr();
    selector->MenuSelectionAt(use_container ? index_of_container : 0);
    if (editor_ref) {
      editor_ref->CloseNow();
    }
    return base::test::RunUntil(
        [&] { return PinHasLoaded(handle, previous, home); });
  };

  ASSERT_TRUE(select(true));
  auto *isolated = handle.Get()->GetContents();
  EXPECT_EQ(index, tab_model()->GetIndexOfTab(handle.Get()));
  EXPECT_EQ(count, tab_model()->count());
  ASSERT_TRUE(handle.Get()->IsPinned());
  EXPECT_EQ("", content::EvalJs(isolated, "document.cookie"));
  ASSERT_TRUE(content::ExecJs(isolated, "document.cookie = 'session=account'"));
  const auto selection = GetPinnedTabContainerSelection(browser(), isolated);
  ASSERT_TRUE(selection);
  EXPECT_EQ(container_id, selection->selected_id);
  ASSERT_TRUE(base::test::RunUntil([&] {
    const auto saved = PinnedTabCodec::ReadPinnedTabs(profile);
    return std::ranges::any_of(saved, [&](const auto &pin) {
      const auto *id = std::get_if<containers::ContainerId>(&pin.container);
      return pin.url == home && pin.is_sidebar_pinned && id &&
             id->value() == container_id;
    });
  }));

  {
    content::WebContentsAddedObserver child_observer;
    ASSERT_TRUE(content::ExecJs(
        isolated,
        content::JsReplace("const link = document.createElement('a');"
                           "link.href = $1; link.target = '_blank';"
                           "link.rel = 'noopener'; document.body.append(link);"
                           "link.click();",
                           embedded_test_server()->GetURL("/title2.html"))));
    auto *child = child_observer.GetWebContents();
    ASSERT_TRUE(child);
    ASSERT_TRUE(content::WaitForLoadStop(child));
    EXPECT_EQ("session=account", content::EvalJs(child, "document.cookie"));
  }

  ASSERT_TRUE(select(false));
  auto *ordinary = handle.Get()->GetContents();
  EXPECT_EQ("session=default", content::EvalJs(ordinary, "document.cookie"));
  ASSERT_TRUE(base::test::RunUntil([&] {
    const auto saved = PinnedTabCodec::ReadPinnedTabs(profile);
    return std::ranges::any_of(saved, [&](const auto &pin) {
      return pin.url == home && pin.is_sidebar_pinned &&
             std::holds_alternative<std::monostate>(pin.container);
    });
  }));

  ASSERT_TRUE(select(true));
  EXPECT_EQ("session=account",
            content::EvalJs(handle.Get()->GetContents(), "document.cookie"));
}

// Growser-gh15
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsContainerBrowserTest,
                       SwitchesPinWithBeforeUnloadHandler) {
  auto* profile = browser()->GetProfile();
  containers::SetContainersEnabled(true, profile->GetPrefs());
  const std::string container_id = AddPinTestContainer(profile);
  ASSERT_FALSE(container_id.empty());
  SetShowPinnedTabs(true);
  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL home = embedded_test_server()->GetURL("/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), home, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  const auto handle = tab_model()->GetActiveTab()->GetHandle();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  const int index = tab_model()->GetIndexOfTab(handle.Get());
  const int count = tab_model()->count();
  auto* original = handle.Get()->GetContents();
  ASSERT_TRUE(content::ExecJs(original, R"(
    document.cookie = 'session=default';
    window.onbeforeunload = event => {
      event.preventDefault();
      event.returnValue = 'unsaved';
    };
  )"));
  content::PrepContentsForBeforeUnloadTest(original);
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return original->NeedToFireBeforeUnload(); }));

  ASSERT_TRUE(SetPinnedTabContainer(browser(), original, container_id));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return PinHasLoaded(handle, original, home); }));
  EXPECT_EQ(index, tab_model()->GetIndexOfTab(handle.Get()));
  EXPECT_EQ(count, tab_model()->count());
  EXPECT_TRUE(handle.Get()->IsPinned());
  auto* current = handle.Get()->GetContents();
  const auto selection = GetPinnedTabContainerSelection(browser(), current);
  ASSERT_TRUE(selection);
  EXPECT_EQ(container_id, selection->selected_id);
  EXPECT_EQ("", content::EvalJs(current, "document.cookie"));
}

// Growser-gh15
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsContainerBrowserTest,
                       PartitionChipColorUpdatesWhenReassigningPin) {
  auto* profile = browser()->GetProfile();
  containers::SetContainersEnabled(true, profile->GetPrefs());
  const std::string blue = AddPinTestContainer(profile, "Blue account",
                                               SK_ColorBLUE);
  const std::string red = AddPinTestContainer(profile, "Red account",
                                              SK_ColorRED);
  ASSERT_FALSE(blue.empty());
  ASSERT_FALSE(red.empty());
  SetShowPinnedTabs(true);
  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL home = embedded_test_server()->GetURL("/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURLWithDisposition(
      browser(), home, ui::mojom::WindowOpenDisposition::kNewForegroundTab,
      ui_test_utils::BROWSER_TEST_WAIT_FOR_LOAD_STOP));
  const auto handle = tab_model()->GetActiveTab()->GetHandle();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  RunLayout();

  const auto painted_chip_color = [&]() -> std::optional<SkColor> {
    auto* chip = browser_view()->toolbar_button_provider()
                     ->GetPageActionBubbleAnchor(kActionShowPartitionedStorage)
                     .GetIfView();
    if (!chip || !chip->GetBackground()) {
      return std::nullopt;
    }
    return chip->GetBackground()->color().ResolveToSkColor(
        chip->GetColorProvider());
  };

  auto* initial = handle.Get()->GetContents();
  ASSERT_TRUE(SetPinnedTabContainer(browser(), initial, blue));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return PinHasLoaded(handle, initial, home) &&
           painted_chip_color() == SK_ColorBLUE;
  }));

  auto* previous = handle.Get()->GetContents();
  ASSERT_TRUE(SetPinnedTabContainer(browser(), previous, red));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return PinHasLoaded(handle, previous, home); }));
  EXPECT_EQ(SK_ColorRED, painted_chip_color());
}

// Growser-gh15
class SidebarPinContainerStartupBrowserTest : public SidebarBrowserTest {
public:
  SidebarPinContainerStartupBrowserTest() {
    set_open_about_blank_on_browser_launch(false);
  }

private:
  base::test::ScopedFeatureList feature_list_{
      containers::features::kContainers};
};

// Growser-gh15
IN_PROC_BROWSER_TEST_F(SidebarPinContainerStartupBrowserTest,
                       PRE_RestoresSelectedContainer) {
  auto *profile = browser()->GetProfile();
  containers::SetContainersEnabled(true, profile->GetPrefs());
  const std::string container_id = AddPinTestContainer(profile);
  ASSERT_FALSE(container_id.empty());
  profile->GetPrefs()->SetBoolean(kSidebarShowPinnedTabs, true);
  SessionStartupPref::SetStartupPref(
      profile, SessionStartupPref(SessionStartupPref::DEFAULT));
  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL home = embedded_test_server()->GetURL("/title1.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), home));
  const auto handle = tab_model()->GetActiveTab()->GetHandle();
  tab_model()->SetTabPinned(tab_model()->active_index(), true);
  auto *original = handle.Get()->GetContents();
  ASSERT_TRUE(SetPinnedTabContainer(browser(), original, container_id));
  ASSERT_TRUE(base::test::RunUntil(
      [&] { return PinHasLoaded(handle, original, home); }));
  ASSERT_TRUE(content::ExecJs(
      handle.Get()->GetContents(),
      "document.cookie = 'session=account; Max-Age=3600; Path=/'"));
  ASSERT_TRUE(base::test::RunUntil([&] {
    const auto saved = PinnedTabCodec::ReadPinnedTabs(profile);
    if (saved.size() != 1 || saved.front().url != home) {
      return false;
    }
    const auto *id =
        std::get_if<containers::ContainerId>(&saved.front().container);
    return id && id->value() == container_id;
  }));
}

// Growser-gh15
IN_PROC_BROWSER_TEST_F(SidebarPinContainerStartupBrowserTest,
                       RestoresSelectedContainer) {
  const auto saved = PinnedTabCodec::ReadPinnedTabs(browser()->GetProfile());
  ASSERT_EQ(1u, saved.size());
  const auto *id =
      std::get_if<containers::ContainerId>(&saved.front().container);
  ASSERT_TRUE(id);
  ASSERT_EQ(1, tab_model()->IndexOfFirstNonPinnedTab());
  auto *pin = tab_model()->GetWebContentsAt(0);
  ASSERT_TRUE(GetPinnedTabHomeURL(pin));
  EXPECT_EQ(saved.front().url, *GetPinnedTabHomeURL(pin));
  const auto selection = GetPinnedTabContainerSelection(browser(), pin);
  ASSERT_TRUE(selection);
  EXPECT_EQ(id->value(), selection->selected_id);

  // Cookies are scoped to the host. The server in this run may use a new port.
  ASSERT_TRUE(embedded_test_server()->Start());
  const GURL home = embedded_test_server()->GetURL("/title1.html");
  content::TestNavigationObserver reopen(pin);
  EditSidebarPin(browser(), pin, u"", home, {});
  tab_model()->ActivateTabAt(0);
  reopen.Wait();
  ASSERT_TRUE(reopen.last_navigation_succeeded());
  EXPECT_EQ(home, reopen.last_navigation_url());
  EXPECT_EQ("session=account", content::EvalJs(pin, "document.cookie"));
}

// Growser-gh15
// A sidebar pin uses the native Container border color and paints only a thin
// outline on the accent layer.
IN_PROC_BROWSER_TEST_F(SidebarPinnedTabsContainerBrowserTest,
                       EntryWearsContainerAccent) {
  containers::SetContainersEnabled(true, browser()->GetProfile()->GetPrefs());

  const std::string container_id = AddPinTestContainer(browser()->GetProfile());
  ASSERT_FALSE(container_id.empty());
  auto container = containers::MakeContainer(container_id, "Pin test account");
  const SkColor expected_color = container->background_color;
  // A real URL, not about:blank: the container is carried by the storage
  // partition the tab is created with, and about:blank does not get one.
  ASSERT_TRUE(embedded_test_server()->Start());
  brave::OpenUrlInContainer(browser(),
                            embedded_test_server()->GetURL("/title1.html"),
                            container);

  content::WebContents* contents = tab_model()->GetActiveWebContents();
  ASSERT_TRUE(contents);
  tab_model()->SetTabPinned(tab_model()->GetIndexOfWebContents(contents), true);
  const int index = tab_model()->GetIndexOfWebContents(contents);
  ASSERT_LT(index, tab_model()->IndexOfFirstNonPinnedTab());

  SetShowPinnedTabs(true);
  ASSERT_GT(HostedBySidebar(), index);

  auto* entry = GetSidebarPinnedTabsView()->GetEntryForTesting(index);
  ASSERT_TRUE(entry);
  ASSERT_TRUE(entry->container_border_color());
  EXPECT_NE(SK_AlphaTRANSPARENT, SkColorGetA(*entry->container_border_color()));

  auto* sidebar = GetSidebarPinnedTabsView();
  const auto active_bar_color = [sidebar](const SidebarPinnedTabView& pin) {
    gfx::Canvas canvas(sidebar->size(), 1.f, /*is_opaque=*/false);
    sidebar->OnPaintBackground(&canvas);
    const int center_y = pin.y() + pin.GetContentsBounds().CenterPoint().y();
    return canvas.GetBitmap().getColor(sidebar->width() - 1, center_y);
  };
  const SkColor container_pin_active_bar = active_bar_color(*entry);
  EXPECT_NE(SK_ColorTRANSPARENT, container_pin_active_bar);

  // Compare the active marker with an unassigned pin, then check that the
  // inactive Container pin still shows its own outline.
  ASSERT_NE(index, 0);
  tab_model()->ActivateTabAt(0);
  RunLayout();
  auto* unassigned = sidebar->GetEntryForTesting(0);
  ASSERT_TRUE(unassigned);
  ASSERT_TRUE(unassigned->is_active_tab());
  EXPECT_EQ(container_pin_active_bar, active_bar_color(*unassigned));
  entry = GetSidebarPinnedTabsView()->GetEntryForTesting(index);
  ASSERT_TRUE(entry);
  EXPECT_FALSE(entry->is_active_tab());
  EXPECT_EQ(expected_color, entry->container_border_color());

  // Painted, not just stored - but the accent lives on its own layer (it has
  // to, to sit above the ink drop), and a layer is absent from any capture of
  // the button's canvas. So the overlay is painted directly and the accent
  // colours are looked for in that.
  {
    views::View* overlay = entry->GetAccentOverlayForTesting();
    ASSERT_TRUE(overlay);
    EXPECT_TRUE(entry->IsAccentOnItsOwnLayer());
    const auto favicon = std::ranges::find_if(
        entry->children(), [](const views::View* child) {
          return views::IsViewClass<views::ImageView>(child);
        });
    ASSERT_NE(entry->children().end(), favicon);
    const gfx::Rect favicon_bounds = (*favicon)->bounds();
    EXPECT_EQ(favicon_bounds.CenterPoint(), overlay->bounds().CenterPoint());
    EXPECT_EQ(overlay->width(), overlay->height());
    auto padded_favicon = favicon_bounds;
    padded_favicon.Outset(2);
    EXPECT_EQ(padded_favicon, overlay->bounds());

    SkBitmap bitmap;
    const gfx::Size size = overlay->size();
    {
      // CanvasPainter rasterises into the bitmap in its destructor: reading it
      // while the painter is alive reports "nothing painted" for a view that
      // painted fine.
      ui::CanvasPainter painter(&bitmap, size, 1.f, SK_ColorTRANSPARENT, false);
      overlay->Paint(
          views::PaintInfo::CreateRootPaintInfo(painter.context(), size));
    }

    int accent_pixels = 0;
    for (int x = 0; x < size.width(); x++) {
      for (int y = 0; y < size.height(); y++) {
        const SkColor color = bitmap.getColor(x, y);
        if (color == expected_color) {
          accent_pixels++;
        }
      }
    }

    if (const char* dir = getenv("GROWSER_TEST_PNG_DIR")) {
      std::optional<std::vector<uint8_t>> png =
          gfx::PNGCodec::EncodeBGRASkBitmap(bitmap, false);
      LOG(ERROR) << "overlay " << size.ToString() << " accent=" << accent_pixels;
      if (png) {
        base::ScopedAllowBlockingForTesting allow_blocking;
        base::WriteFile(base::FilePath::FromUTF8Unsafe(dir).AppendASCII(
                            "sidebar-entry-accent.png"),
                        *png);
      }
    }

    EXPECT_GT(accent_pixels, 0) << "the accent never reached the pixels";

    // At 1x scale each center line intersects one pixel at each edge.
    int center_column_pixels = 0;
    int center_row_pixels = 0;
    const int center = size.width() / 2;
    for (int i = 0; i < size.width(); ++i) {
      if (SkColorGetA(bitmap.getColor(center, i)) != 0) {
        ++center_column_pixels;
      }
      if (SkColorGetA(bitmap.getColor(i, center)) != 0) {
        ++center_row_pixels;
      }
    }
    EXPECT_EQ(2, center_column_pixels);
    EXPECT_EQ(2, center_row_pixels);
    EXPECT_EQ(SK_ColorTRANSPARENT, bitmap.getColor(0, 0));
    EXPECT_EQ(SK_ColorTRANSPARENT, bitmap.getColor(center, center));
  }

  // A tab in no container is drawn plain - the entries the fixture pinned.
  auto* plain = GetSidebarPinnedTabsView()->GetEntryForTesting(0);
  ASSERT_TRUE(plain);
  EXPECT_FALSE(plain->container_border_color().has_value());
  EXPECT_FALSE(plain->GetAccentOverlayForTesting()->GetVisible());

  // Editing a Container in Settings updates its pinned tab without switching
  // tabs or reloading the page.
  containers::ContainersSettingsHandler settings(
      browser()->GetProfile()->GetPrefs());
  base::test::TestFuture<
      std::optional<containers::mojom::ContainerOperationError>> update_result;
  container->background_color = SK_ColorRED;
  settings.UpdateContainer(std::move(container), update_result.GetCallback());
  ASSERT_EQ(std::nullopt, update_result.Get());
  EXPECT_EQ(SK_ColorRED, entry->container_border_color());
  EXPECT_EQ(contents, tab_model()->GetWebContentsAt(index));
}


// Growser-149
// The sidebar's shape: pinned tabs at the very top, and what is left of the
// legacy sidebar at the bottom with the settings gear behind a separator. No
// way to add or rearrange those buttons any more - the add button is not built
// at all, and neither the items nor the sidebar itself carries a context menu.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, PinnedTabsOnTopLegacyAtTheBottom) {
  auto* control = GetSidebarControlView();
  ASSERT_TRUE(control);

  // Growser-gh77: the pinned tabs scroll inside a scroll view, and their add
  // button follows that scroll view as its sibling, so it stays put.
  const auto& children = control->children();
  ASSERT_GE(children.size(), 5u);
  auto* pins_scroll =
      views::ScrollView::GetScrollViewForContents(GetSidebarPinnedTabsView());
  ASSERT_TRUE(pins_scroll);
  EXPECT_EQ(pins_scroll, children.front())
      << "pinned tabs must be the first thing in the sidebar";
  EXPECT_EQ(GetSidebarSettingsButton(), children.back())
      << "the settings gear must be the last";

  const auto index_of = [&children](const views::View* view) {
    return std::ranges::find(children, view) - children.begin();
  };
  auto* add_pin = GetSidebarPinnedTabsView()->GetAddPinButtonForTesting();
  ASSERT_TRUE(add_pin);
  EXPECT_EQ(control, add_pin->parent())
      << "the add button must not scroll with the pins";
  EXPECT_EQ(1, index_of(add_pin))
      << "the add button must follow the pinned tabs";
  EXPECT_LT(index_of(add_pin), index_of(GetSidebarBottomSeparator()));
  EXPECT_LT(index_of(GetSidebarBottomSeparator()),
            index_of(GetSidebarItemsScrollViewAsView()))
      << "the separator divides the pinned tabs from the bottom block";
  EXPECT_LT(index_of(GetSidebarItemsScrollViewAsView()),
            index_of(GetSidebarSettingsButton()));

  EXPECT_FALSE(SidebarHasAddButton())
      << "the add button must not be built at all";
  EXPECT_FALSE(control->context_menu_controller())
      << "the sidebar itself must not offer a context menu";

  // The accessor hands back a raw_ptr, so take it as one.
  auto items = GetSidebarItemsContentsView(controller());
  ASSERT_TRUE(items);
  EXPECT_FALSE(items->context_menu_controller());
  for (views::View* item : items->children()) {
    EXPECT_FALSE(item->context_menu_controller())
        << "a legacy sidebar button must not offer a context menu";
    EXPECT_FALSE(item->drag_controller())
        << "legacy sidebar buttons must not be draggable";
  }
}

#if BUILDFLAG(ENABLE_TOR)
class SidebarTorBrowserTest : public SidebarBrowserTest {
 public:
  SidebarTorBrowserTest() = default;
  ~SidebarTorBrowserTest() override = default;

  void SetUpOnMainThread() override {
    SidebarBrowserTest::SetUpOnMainThread();
    host_resolver()->AddRule("*", "127.0.0.1");
    embedded_test_server()->RegisterRequestMonitor(base::BindRepeating(
        &SidebarTorBrowserTest::MonitorRequest, base::Unretained(this)));
    ASSERT_TRUE(embedded_test_server()->Start());
  }

 protected:
  // Runs on the test server's IO thread.
  void MonitorRequest(const net::test_server::HttpRequest& request) {
    if (request.relative_url != "/favicon.ico") {
      return;
    }
    const auto host = request.headers.find("Host");
    if (host == request.headers.end()) {
      return;
    }
    if (host->second.starts_with("tor-only.test")) {
      ++tor_item_favicon_requests_;
    } else if (host->second.starts_with("regular-only.test")) {
      ++regular_item_favicon_requests_;
    }
  }

  std::atomic<int> tor_item_favicon_requests_ = 0;
  std::atomic<int> regular_item_favicon_requests_ = 0;
};

// A web item's favicon falls back to ImageFetcherService, which uses the
// system network context. A Tor window must never use it, because the request
// would go straight to the item's host instead of through Tor. The Tor proxy is
// not reachable in tests, so any request for the Tor item's favicon that
// reaches the test server has bypassed Tor.
IN_PROC_BROWSER_TEST_F(SidebarTorBrowserTest,
                       TorWindowSidebarFaviconNotFetchedOutsideTor) {
  BrowserWindowInterface* tor_browser =
      TorProfileManager::SwitchToTorProfile(browser()->GetProfile());
  ASSERT_TRUE(tor_browser);
  Profile* tor_profile = tor_browser->GetProfile();
  ASSERT_TRUE(tor_profile->IsTor());
  ASSERT_TRUE(sidebar::SidebarController::From(tor_browser));

  // Add a web item in the Tor window. Its favicon is not in the regular
  // profile's favicon database, which is the normal case for a page that was
  // only visited over Tor.
  SidebarServiceFactory::GetForProfile(tor_profile)
      ->AddItem(SidebarItem::CreateWebTabItem(
          embedded_test_server()->GetURL("tor-only.test", "/"), u"tor-only"));

  // Opening another Tor window builds a new SidebarModel, which fetches the
  // favicon of every stored item again.
  chrome::OpenEmptyWindow(tor_profile);

  // Control: a web item added in the regular window still gets its favicon
  // from the network. Waiting for it makes sure the favicon lookups had time
  // to run.
  SidebarServiceFactory::GetForProfile(browser()->GetProfile())
      ->AddItem(SidebarItem::CreateWebTabItem(
          embedded_test_server()->GetURL("regular-only.test", "/"),
          u"regular-only"));
  WaitUntil(base::BindLambdaForTesting(
      [&]() { return regular_item_favicon_requests_ > 0; }));

  // Give any late request from the Tor windows a chance to arrive.
  base::RunLoop run_loop;
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, run_loop.QuitClosure(), TestTimeouts::tiny_timeout());
  run_loop.Run();

  EXPECT_EQ(0, tor_item_favicon_requests_);
}
#endif  // BUILDFLAG(ENABLE_TOR)

// Growser-gh18: browser fullscreen (F11, the green button on macOS) keeps the
// sidebar at its width, and leaving fullscreen keeps it too.
IN_PROC_BROWSER_TEST_F(SidebarBrowserTest, BrowserFullscreenKeepsTheSidebar) {
  auto* sidebar = GetSidebarContainerView();
  RunScheduledLayouts();
  ASSERT_TRUE(sidebar->IsSidebarVisible());
  const int width = sidebar->width();
  ASSERT_GT(width, 0);

  ui_test_utils::ToggleFullscreenModeAndWait(browser());
  ASSERT_TRUE(browser_view()->IsFullscreen());
  RunScheduledLayouts();
  EXPECT_TRUE(sidebar->IsSidebarVisible());
  EXPECT_EQ(width, sidebar->width()) << "sidebar width in fullscreen";

  ui_test_utils::ToggleFullscreenModeAndWait(browser());
  ASSERT_FALSE(browser_view()->IsFullscreen());
  RunScheduledLayouts();
  EXPECT_TRUE(sidebar->IsSidebarVisible());
  EXPECT_EQ(width, sidebar->width()) << "sidebar width after fullscreen";
}

}  // namespace sidebar
