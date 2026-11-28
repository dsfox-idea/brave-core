/* Copyright (c) 2023 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/ui/webui/welcome_page/welcome_dom_handler.h"

#include "base/check.h"
#include "base/check_op.h"
#include "base/feature_list.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "brave/browser/brave_browser_features.h"
#include "brave/common/importer/importer_constants.h"
#include "brave/components/brave_education/buildflags.h"
#include "chrome/browser/metrics/metrics_reporting_state.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/chrome_pages.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/grit/branded_strings.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"

#if BUILDFLAG(ENABLE_BRAVE_EDUCATION)
#include "brave/components/brave_education/education_urls.h"
#include "brave/components/brave_education/features.h"
#endif

namespace {

constexpr char16_t kChromeBetaMacBrowserName[] = u"Chrome Beta";
constexpr char16_t kChromeDevMacBrowserName[] = u"Chrome Dev";
constexpr char16_t kChromeBetaLinuxBrowserName[] = u"Google Chrome (beta)";
constexpr char16_t kChromeDevLinuxBrowserName[] = u"Google Chrome (unstable)";

bool IsChromeBeta(const std::u16string& browser_name) {
  return browser_name ==
             l10n_util::GetStringUTF16(IDS_CHROME_SHORTCUT_NAME_BETA) ||
         browser_name == kChromeBetaMacBrowserName ||
         browser_name == kChromeBetaLinuxBrowserName;
}

bool IsChromeDev(const std::u16string& browser_name) {
  return browser_name ==
             l10n_util::GetStringUTF16(IDS_CHROME_SHORTCUT_NAME_DEV) ||
         browser_name == kChromeDevMacBrowserName ||
         browser_name == kChromeDevLinuxBrowserName;
}

#if BUILDFLAG(ENABLE_BRAVE_EDUCATION)
bool ShouldRedirectToGettingStartedPage() {
  return base::FeatureList::IsEnabled(
      brave_education::features::kShowGettingStartedPage);
}
#endif  // BUILDFLAG(ENABLE_BRAVE_EDUCATION)

}  // namespace

WelcomeDOMHandler::WelcomeDOMHandler(Profile* profile)
    : profile_(profile)
#if BUILDFLAG(ENABLE_BRAVE_EDUCATION)
      ,
      brave_education_server_checker_(*profile->GetPrefs(),
                                      profile->GetURLLoaderFactory())
#endif  // BUILDFLAG(ENABLE_BRAVE_EDUCATION)
{
  base::MakeRefCounted<shell_integration::DefaultSchemeClientWorker>(
      GURL("https://browser-education.brave.com"))
      ->StartCheckIsDefaultAndGetDefaultClientName(
          base::BindOnce(&WelcomeDOMHandler::OnGetDefaultBrowser,
                         weak_ptr_factory_.GetWeakPtr()));
}

WelcomeDOMHandler::~WelcomeDOMHandler() = default;

BrowserWindowInterface* WelcomeDOMHandler::GetBrowser() {
  return GlobalBrowserCollection::GetInstance()->FindBrowserWithTab(
      web_ui()->GetWebContents());
}

void WelcomeDOMHandler::RegisterMessages() {
  web_ui()->RegisterMessageCallback(
      "importNowRequested",
      base::BindRepeating(&WelcomeDOMHandler::HandleImportNowRequested,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "openSettingsPage",
      base::BindRepeating(&WelcomeDOMHandler::HandleOpenSettingsPage,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "getDefaultBrowser",
      base::BindRepeating(&WelcomeDOMHandler::HandleGetDefaultBrowser,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "getWelcomeCompleteURL",
      base::BindRepeating(&WelcomeDOMHandler::HandleGetWelcomeCompleteURL,
                          base::Unretained(this)));
  web_ui()->RegisterMessageCallback(
      "setMetricsReportingEnabled",
      base::BindRepeating(&WelcomeDOMHandler::HandleSetMetricsReportingEnabled,
                          base::Unretained(this)));
}

// growser (#92): the answer to the crash-reporting checkbox on the welcome
// screen. It goes through ChangeMetricsReportingState() rather than writing the
// preference, because that function is what also writes the platform consent
// store the crash handler reads - the registry value on Windows, the consent
// file on macOS. Writing the pref alone would leave a browser that says it
// reports crashes and does not, or the reverse.
//
// In this build the preference's consumers are crash reports and - until
// #104 flipped its compiled default off - Domain Reliability, which read
// this consent as permission to upload connectivity beacons to Google. UMA
// and P3A are compiled out (#38, #98). If a bump adds a new consumer of
// this pref, it inherits the crash-consent answer - check what it does
// with it (#104 is the precedent).
void WelcomeDOMHandler::HandleSetMetricsReportingEnabled(
    const base::ListValue& args) {
  CHECK_EQ(1U, args.size());
  if (!args[0].is_bool()) {
    return;
  }
  metrics::ChangeMetricsReportingState(
      args[0].GetBool(),
      metrics::ChangeMetricsReportingStateCalledFrom::kUiFirstRun);
}

void WelcomeDOMHandler::HandleImportNowRequested(const base::ListValue& args) {
  chrome::ShowSettingsSubPageInTabbedBrowser(GetBrowser(),
                                             chrome::kImportDataSubPage);
}

void WelcomeDOMHandler::HandleGetDefaultBrowser(const base::ListValue& args) {
  CHECK_EQ(1U, args.size());
  const auto& callback_id = args[0].GetString();
  AllowJavascript();
  ResolveJavascriptCallback(base::Value(callback_id),
                            base::Value(default_browser_name_));
}

void WelcomeDOMHandler::OnGetDefaultBrowser(
    shell_integration::DefaultWebClientState state,
    const std::u16string& name) {
  std::u16string browser_name = name;
#if BUILDFLAG(IS_MAC)
  base::ReplaceSubstringsAfterOffset(&browser_name, 0, u".app", u"");
#endif
  if (IsChromeBeta(browser_name)) {
    browser_name = base::UTF8ToUTF16(std::string(kGoogleChromeBrowserBeta));
  } else if (IsChromeDev(browser_name)) {
    browser_name = base::UTF8ToUTF16(std::string(kGoogleChromeBrowserDev));
  }
  default_browser_name_ = browser_name;
}

void WelcomeDOMHandler::HandleOpenSettingsPage(const base::ListValue& args) {
  CHECK(profile_);
  auto* browser =
      ProfileBrowserCollection::GetForProfile(profile_)->FindTabbedBrowser();
  if (browser) {
    content::OpenURLParams open_params(
        GURL("chrome://settings/privacy"), content::Referrer(),
        ui::mojom::WindowOpenDisposition::kNewBackgroundTab,
        ui::PAGE_TRANSITION_AUTO_TOPLEVEL, false);
    browser->OpenURL(open_params, /*navigation_handle_callback=*/{});
  }
}

void WelcomeDOMHandler::HandleGetWelcomeCompleteURL(
    const base::ListValue& args) {
  CHECK_EQ(1U, args.size());
  const auto& callback_id = args[0].GetString();
  AllowJavascript();
#if BUILDFLAG(ENABLE_BRAVE_EDUCATION)
  if (!ShouldRedirectToGettingStartedPage()) {
    OnGettingStartedServerCheck(callback_id, /* available */ false);
    return;
  }
  brave_education_server_checker_.IsServerPageAvailable(
      brave_education::EducationPageType::kGettingStarted,
      base::BindOnce(&WelcomeDOMHandler::OnGettingStartedServerCheck,
                     weak_ptr_factory_.GetWeakPtr(), callback_id));
#else
  OnGettingStartedServerCheck(callback_id, /* available */ false);
#endif  // BUILDFLAG(ENABLE_BRAVE_EDUCATION)
}

void WelcomeDOMHandler::OnGettingStartedServerCheck(
    const std::string& callback_id,
    bool available) {
  if (!IsJavascriptAllowed()) {
    return;
  }
  GURL url;
#if BUILDFLAG(ENABLE_BRAVE_EDUCATION)
  if (available) {
    url = brave_education::GetEducationPageBrowserURL(
        brave_education::EducationPageType::kGettingStarted);
  } else {
    url = GURL(chrome::kChromeUINewTabURL);
  }
#else
  url = GURL(chrome::kChromeUINewTabURL);
#endif  // BUILDFLAG(ENABLE_BRAVE_EDUCATION)
  ResolveJavascriptCallback(base::Value(callback_id), base::Value(url.spec()));
}
