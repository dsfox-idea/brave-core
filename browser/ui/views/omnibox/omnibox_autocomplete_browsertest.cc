/* Copyright (c) 2019 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include <memory>
#include <string>

#include "brave/components/constants/pref_names.h"
#include "brave/components/omnibox/browser/brave_omnibox_prefs.h"
#include "brave/components/omnibox/browser/growser_secondary_search.h"
#include "brave/components/search_engines/brave_search_engines_pref_names.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_popup_view_views.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/search_test_utils.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/omnibox/browser/autocomplete_match_type.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/test_navigation_observer.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/views/controls/textfield/textfield_controller.h"

class OmniboxAutocompleteTest : public InProcessBrowserTest {
 public:
  LocationBarView* location_bar_view() {
    auto* browser_view = BrowserView::GetBrowserViewForBrowser(browser());
    return browser_view->toolbar()->location_bar_view();
  }
  OmniboxViewViews* omnibox_view() {
    return location_bar_view()->omnibox_view();
  }
  OmniboxEditModel* edit_model() {
    return location_bar_view()->GetOmniboxController()->edit_model();
  }
  OmniboxController* controller() {
    return location_bar_view()->GetOmniboxController();
  }
};

IN_PROC_BROWSER_TEST_F(OmniboxAutocompleteTest,
                       SecondaryEngineIsExplicitQueryChoice) {
  embedded_test_server()->ServeFilesFromSourceDirectory("chrome/test/data");
  ASSERT_TRUE(embedded_test_server()->Start());
  auto* profile = browser()->GetProfile();
  auto* service = TemplateURLServiceFactory::GetForProfile(profile);
  search_test_utils::WaitForTemplateURLServiceToLoad(service);

  const auto add_engine = [&](const std::u16string& name,
                              const std::string& label) {
    TemplateURLData data;
    data.SetShortName(name);
    data.SetKeyword(name);
    data.SetURL(embedded_test_server()->GetURL("/title1.html").spec() +
                "?engine=" + label + "&q={searchTerms}");
    data.is_active = TemplateURLData::ActiveStatus::kTrue;
    return service->Add(std::make_unique<TemplateURL>(data));
  };
  auto* primary = add_engine(u"Primary", "primary");
  auto* secondary = add_engine(u"Secondary", "secondary");
  ASSERT_TRUE(primary);
  ASSERT_TRUE(secondary);
  service->SetUserSelectedDefaultSearchProvider(primary);

  auto* prefs = profile->GetPrefs();
  const auto& result = controller()->autocomplete_controller()->result();
  const auto has_secondary_match = [&] {
    return result.size() > 1 &&
           brave::IsGrowserSecondarySearchMatch(result.match_at(1));
  };
  const auto type = [&](const std::u16string& text) {
    omnibox_view()->RequestFocus();
    omnibox_view()->SetUserText(text, /*update_popup=*/true);
    edit_model()->StartAutocomplete(false);
  };
  type(u"local query");
  ASSERT_TRUE(has_secondary_match());
  EXPECT_EQ(result.match_at(1).destination_url,
            GURL("https://www.perplexity.ai/search?q=local+query"));

  prefs->SetString(prefs::kGrowserSecondarySearchEngine, "");
  type(u"local query");
  EXPECT_FALSE(has_secondary_match());

  prefs->SetString(prefs::kGrowserSecondarySearchEngine, secondary->sync_guid());
  type(u"https://example.test/");
  EXPECT_FALSE(has_secondary_match());

  type(u"local query");
  ASSERT_TRUE(has_secondary_match());
  EXPECT_NE(std::u16string::npos,
            result.match_at(1).description.find(u"Shift + Enter"));
  const auto accessible_label = omnibox::AutocompleteMatchToAccessibilityLabel(
      result.match_at(1), u"", u"local query", 1, result.size());
  EXPECT_NE(std::u16string::npos, accessible_label.find(u"Secondary"));
  EXPECT_NE(std::u16string::npos, accessible_label.find(u"Shift + Enter"));
  EXPECT_EQ(embedded_test_server()->GetURL(
                "/title1.html?engine=primary&q=local+query"),
            result.match_at(0).destination_url);
  const auto expected_url = embedded_test_server()->GetURL(
      "/title1.html?engine=secondary&q=local+query");
  EXPECT_EQ(expected_url, result.match_at(1).destination_url);

  content::TestNavigationObserver navigation(expected_url);
  navigation.WatchExistingWebContents();
  // Drive the field's key handler without depending on foreground focus.
  auto* textfield = omnibox_view();
  auto* handler = static_cast<views::TextfieldController*>(textfield);
  ASSERT_TRUE(handler->HandleKeyEvent(
      textfield, ui::KeyEvent(ui::EventType::kKeyPressed, ui::VKEY_RETURN,
                              ui::EF_SHIFT_DOWN)));
  navigation.Wait();
  EXPECT_TRUE(navigation.last_navigation_succeeded());
}

IN_PROC_BROWSER_TEST_F(OmniboxAutocompleteTest, AutocompleteDisabledTest) {
  EXPECT_FALSE(controller()->IsPopupOpen());
  EXPECT_TRUE(location_bar_view()
                  ->GetOmniboxController()
                  ->autocomplete_controller()
                  ->result()
                  .empty());

  // Initially autocomplete is enabled.
  EXPECT_TRUE(browser()->GetProfile()->GetPrefs()->GetBoolean(
      omnibox::kAutocompleteEnabled));

  omnibox_view()->SetUserText(u"foo", /* update_popup=*/true);
  edit_model()->StartAutocomplete(false);

  // Check popup is opened and results are not empty.
  EXPECT_FALSE(location_bar_view()
                   ->GetOmniboxController()
                   ->autocomplete_controller()
                   ->result()
                   .empty());
  EXPECT_TRUE(controller()->IsPopupOpen());

  location_bar_view()->GetOmniboxController()->StopAutocomplete(
      /*clear_result=*/true);

  browser()->GetProfile()->GetPrefs()->SetBoolean(omnibox::kAutocompleteEnabled,
                                                  false);
  omnibox_view()->SetUserText(u"bar", /* update_popup=*/true);
  edit_model()->StartAutocomplete(false);

  // Check popup isn't opened and result is empty.
  EXPECT_TRUE(location_bar_view()
                  ->GetOmniboxController()
                  ->autocomplete_controller()
                  ->result()
                  .empty());
  EXPECT_FALSE(controller()->IsPopupOpen());
}

// Regression test for https://github.com/brave/brave-browser/issues/59437
// Typing a math expression in the omnibox in a private window should not crash.
IN_PROC_BROWSER_TEST_F(OmniboxAutocompleteTest,
                       CalculatorProviderPrivateWindowNoCrash) {
  // Create a private window.
  BrowserWindowInterface* private_browser = CreateIncognitoBrowser();
  ASSERT_TRUE(private_browser);

  auto* private_browser_view =
      BrowserView::GetBrowserViewForBrowser(private_browser);
  auto* private_omnibox_view =
      private_browser_view->toolbar()->location_bar_view()->omnibox_view();
  auto* private_edit_model = private_browser_view->toolbar()
                                 ->location_bar_view()
                                 ->GetOmniboxController()
                                 ->edit_model();

  // Type a math expression that triggers the calculator provider.
  // If we reach the end of this test without crashing, it passes.
  private_omnibox_view->SetUserText(u"41625 / 300", /*update_popup=*/true);
  private_edit_model->StartAutocomplete(false);
}
