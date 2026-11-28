// Copyright (c) 2025 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/webui/brave_new_tab_page_refresh/new_tab_page_handler.h"

#include <optional>
#include <utility>

#include "base/check.h"
#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/callback_helpers.h"
#include "base/logging.h"
#include "base/task/thread_pool.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/types/to_address.h"
#include "brave/browser/brave_stats/first_run_util.h"
#include "build/build_config.h"
#include "brave/browser/ui/webui/brave_new_tab_page_refresh/background_facade.h"
#include "brave/browser/ui/webui/brave_new_tab_page_refresh/custom_image_chooser.h"
#include "brave/browser/ui/webui/brave_new_tab_page_refresh/sponsored_sites_facade.h"
#include "brave/browser/ui/webui/brave_new_tab_page_refresh/top_sites_facade.h"
#include "brave/browser/ui/webui/brave_new_tab_page_refresh/vpn_facade.h"
#include "brave/components/brave_ads/buildflags/buildflags.h"
#include "brave/components/brave_perf_predictor/common/pref_names.h"
#include "brave/components/brave_search/common/brave_search_utils.h"
#include "brave/components/brave_search_conversion/pref_names.h"
#include "brave/components/brave_shields/core/common/pref_names.h"
#include "brave/components/brave_talk/buildflags/buildflags.h"
#include "brave/components/icon_pack/icon_pack_component_installer.h"
#include "brave/components/constants/brave_switches.h"
#include "brave/components/constants/pref_names.h"
#include "brave/components/constants/url_constants.h"
#include "brave/components/misc_metrics/brave_search_metrics.h"
#include "brave/components/misc_metrics/navigation_source_metrics.h"
#include "brave/components/misc_metrics/new_tab_metrics.h"
#include "brave/components/misc_metrics/page_metrics.h"
#include "brave/components/ntp_background_images/browser/sponsored_content/new_tab_takeover/new_tab_takeover_disclosure_tooltip_util.h"
#include "brave/components/ntp_background_images/common/pref_names.h"
#include "brave/components/search_engines/brave_prepopulated_engines.h"
#include "chrome/browser/autocomplete/chrome_autocomplete_scheme_classifier.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/ui/browser_window/public/browser_window_features.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/common/pref_names.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/search_engine_type.h"
#include "components/search_engines/template_url_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/fetch_api.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/metrics_proto/omnibox_event.pb.h"
#include "third_party/metrics_proto/omnibox_input_type.pb.h"
#include "third_party/re2/src/re2/re2.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "ui/base/window_open_disposition_utils.h"
#include "url/gurl.h"

#if BUILDFLAG(ENABLE_BRAVE_ADS)
#include "brave/components/brave_ads/core/public/prefs/pref_names.h"
#endif  // BUILDFLAG(ENABLE_BRAVE_ADS)

#if BUILDFLAG(ENABLE_BRAVE_TALK)
#include "brave/components/brave_talk/pref_names.h"
#endif

namespace brave_new_tab_page_refresh {

namespace {

// Growser-190: a ceiling on the icon pack we will read. The bundled pack is
// about 2 MB and the whole point of the component is that it can grow, so this
// is generous rather than tight - it exists so a wrong path or a corrupt
// install cannot make the browser read something enormous into memory, not to
// police the pack's size.
constexpr size_t kMaxIconPackBytes = 32 * 1024 * 1024;

bool IsSponsoredAdsEnabled(const PrefService& pref_service) {
#if BUILDFLAG(ENABLE_BRAVE_ADS)
  return pref_service.GetBoolean(brave_ads::prefs::kSponsoredEnabled);
#else
  return false;
#endif  // BUILDFLAG(ENABLE_BRAVE_ADS)
}

void SetSponsoredAdsEnabled(PrefService& pref_service, bool enabled) {
#if BUILDFLAG(ENABLE_BRAVE_ADS)
  pref_service.SetBoolean(brave_ads::prefs::kSponsoredEnabled, enabled);
#endif  // BUILDFLAG(ENABLE_BRAVE_ADS)
}

}  // namespace

NewTabPageHandler::NewTabPageHandler(
    mojo::PendingReceiver<mojom::NewTabPageHandler> receiver,
    std::unique_ptr<CustomImageChooser> custom_image_chooser,
    std::unique_ptr<BackgroundFacade> background_facade,
    std::unique_ptr<SponsoredSitesFacade> sponsored_sites_facade,
    std::unique_ptr<TopSitesFacade> top_sites_facade,
    std::unique_ptr<VPNFacade> vpn_facade,
    std::unique_ptr<ChromeAutocompleteSchemeClassifier> scheme_classifier,
    content::WebContents& web_contents,
    PrefService& pref_service,
    TemplateURLService& template_url_service,
    misc_metrics::NewTabMetrics& new_tab_metrics,
    misc_metrics::PageMetrics* page_metrics,
    bool was_restored)
    : receiver_(this, std::move(receiver)),
      update_observer_(pref_service, top_sites_facade.get()),
      custom_image_chooser_(std::move(custom_image_chooser)),
      background_facade_(std::move(background_facade)),
      sponsored_sites_facade_(std::move(sponsored_sites_facade)),
      top_sites_facade_(std::move(top_sites_facade)),
      vpn_facade_(std::move(vpn_facade)),
      scheme_classifier_(std::move(scheme_classifier)),
      web_contents_(web_contents),
      pref_service_(pref_service),
      template_url_service_(template_url_service),
      new_tab_metrics_(new_tab_metrics),
      was_restored_(was_restored) {
  CHECK(custom_image_chooser_);
  CHECK(background_facade_);
  CHECK(sponsored_sites_facade_);
  CHECK(top_sites_facade_);
  CHECK(vpn_facade_);
  CHECK(scheme_classifier_);

  if (page_metrics) {
    brave_search_metrics_ = &page_metrics->brave_search_metrics();
    navigation_source_metrics_ = &page_metrics->navigation_source_metrics();
  }

  update_observer_.SetCallback(base::BindRepeating(&NewTabPageHandler::OnUpdate,
                                                   weak_factory_.GetWeakPtr()));

  sponsored_sites_facade_->SetSitesUpdatedCallback(base::BindRepeating(
      &NewTabPageHandler::OnSponsoredSitesUpdate, weak_factory_.GetWeakPtr()));
}

NewTabPageHandler::~NewTabPageHandler() = default;

void NewTabPageHandler::SetNewTabPage(
    mojo::PendingRemote<mojom::NewTabPage> page) {
  page_.reset();
  page_.Bind(std::move(page));
}

void NewTabPageHandler::GetBackgroundsEnabled(
    GetBackgroundsEnabledCallback callback) {
  bool backgrounds_enabled = pref_service_->GetBoolean(
      ntp_background_images::prefs::kNewTabPageShowBackgroundImage);
  std::move(callback).Run(backgrounds_enabled);
}

void NewTabPageHandler::SetBackgroundsEnabled(
    bool enabled,
    SetBackgroundsEnabledCallback callback) {
  pref_service_->SetBoolean(
      ntp_background_images::prefs::kNewTabPageShowBackgroundImage, enabled);
  std::move(callback).Run();
}

void NewTabPageHandler::GetNewTabTakeoversEnabled(
    GetNewTabTakeoversEnabledCallback callback) {
  std::move(callback).Run(IsSponsoredAdsEnabled(*pref_service_));
}

void NewTabPageHandler::SetNewTabTakeoversEnabled(
    bool enabled,
    SetNewTabTakeoversEnabledCallback callback) {
  SetSponsoredAdsEnabled(*pref_service_, enabled);
  std::move(callback).Run();
}

void NewTabPageHandler::GetBraveBackgrounds(
    GetBraveBackgroundsCallback callback) {
  std::move(callback).Run(background_facade_->GetBraveBackgrounds());
}

void NewTabPageHandler::GetCustomBackgrounds(
    GetCustomBackgroundsCallback callback) {
  std::move(callback).Run(background_facade_->GetCustomBackgrounds());
}

void NewTabPageHandler::GetSelectedBackground(
    GetSelectedBackgroundCallback callback) {
  std::move(callback).Run(background_facade_->GetSelectedBackground());
}

void NewTabPageHandler::GetNewTabTakeoverBackground(
    GetNewTabTakeoverBackgroundCallback callback) {
  // Do not show New Tab Takeovers for restored tabs.
  // TODO(https://github.com/brave/brave-browser/issues/51359): Use tab
  // visibility instead of `was_restored_` flag.
  if (was_restored_) {
    // Reset `was_restored_` flag so with the next reload the current tab won't
    // be treated as a restored tab.
    was_restored_ = false;
    return std::move(callback).Run(nullptr);
  }

  background_facade_->GetNewTabTakeoverBackground(
      base::BindOnce(&NewTabPageHandler::OnGetNewTabTakeoverBackground,
                     weak_factory_.GetWeakPtr(), std::move(callback)));
}

void NewTabPageHandler::OnGetNewTabTakeoverBackground(
    GetNewTabTakeoverBackgroundCallback callback,
    mojom::NewTabTakeoverBackgroundPtr new_tab_takeover_background) {
  if (new_tab_takeover_background) {
    new_tab_takeover_background
        ->should_auto_display_new_tab_takeover_disclosure =
        ntp_background_images::ShouldAutoDisplayNewTabTakeoverDisclosureTooltip(
            *pref_service_);
  }
  std::move(callback).Run(std::move(new_tab_takeover_background));
}

void NewTabPageHandler::SelectBackground(
    mojom::SelectedBackgroundPtr background,
    SelectBackgroundCallback callback) {
  background_facade_->SelectBackground(std::move(background));
  std::move(callback).Run();
}

void NewTabPageHandler::ShowCustomBackgroundChooser(
    ShowCustomBackgroundChooserCallback callback) {
  custom_image_chooser_->ShowDialog(
      base::BindOnce(&NewTabPageHandler::OnCustomBackgroundsSelected,
                     weak_factory_.GetWeakPtr(), std::move(callback)));
}

void NewTabPageHandler::RemoveCustomBackground(
    const std::string& background_url,
    RemoveCustomBackgroundCallback callback) {
  background_facade_->RemoveCustomBackground(background_url,
                                             std::move(callback));
}

void NewTabPageHandler::NotifyNewTabTakeoverLogoClicked(
    const std::string& wallpaper_id,
    const std::string& creative_instance_id,
    const std::string& destination_url,
    brave_ads::mojom::NewTabPageAdMetricType mojom_ad_metric_type,
    NotifyNewTabTakeoverLogoClickedCallback callback) {
  background_facade_->NotifyNewTabTakeoverLogoClicked(
      wallpaper_id, creative_instance_id, destination_url,
      mojom_ad_metric_type);
  std::move(callback).Run();
}

void NewTabPageHandler::SuppressNewTabTakeoverDisclosureTooltipAutoDisplay(
    SuppressNewTabTakeoverDisclosureTooltipAutoDisplayCallback callback) {
  ntp_background_images::SuppressNewTabTakeoverDisclosureTooltip(
      *pref_service_);
  std::move(callback).Run();
}

void NewTabPageHandler::NotifyNewTabTakeoverDisclosureTooltipAutoDisplayed(
    NotifyNewTabTakeoverDisclosureTooltipAutoDisplayedCallback callback) {
  if (ntp_background_images::ShouldAutoDisplayNewTabTakeoverDisclosureTooltip(
          *pref_service_)) {
    ntp_background_images::RecordNewTabTakeoverDisclosureTooltipWasDisplayed(
        *pref_service_);
  }
  std::move(callback).Run();
}

void NewTabPageHandler::GetShowSearchBox(GetShowSearchBoxCallback callback) {
  std::move(callback).Run(pref_service_->GetBoolean(
      brave_search_conversion::prefs::kShowNTPSearchBox));
}

void NewTabPageHandler::SetShowSearchBox(bool show_search_box,
                                         SetShowSearchBoxCallback callback) {
  pref_service_->SetBoolean(brave_search_conversion::prefs::kShowNTPSearchBox,
                            show_search_box);
  std::move(callback).Run();
}

void NewTabPageHandler::GetCookieEncryptionState(
    GetCookieEncryptionStateCallback callback) {
#if BUILDFLAG(IS_MAC)
  std::move(callback).Run(
      pref_service_->GetBoolean(kGrowserCookieEncryptionEnabled),
      pref_service_->GetBoolean(kGrowserCookieEncryptionPromoDismissed));
#else
  // Cookie encryption is a macOS keychain feature (the promo speaks of "this
  // Mac" and the keychain "Always Allow" prompt). Elsewhere cookies are already
  // encrypted at the OS layer - DPAPI on Windows - so report it as on and never
  // show the opt-in promo.
  std::move(callback).Run(/*enabled=*/true, /*dismissed=*/false);
#endif
}

void NewTabPageHandler::SetCookieEncryptionEnabled(
    bool enabled,
    SetCookieEncryptionEnabledCallback callback) {
  pref_service_->SetBoolean(kGrowserCookieEncryptionEnabled, enabled);
  std::move(callback).Run();
}

void NewTabPageHandler::SetCookieEncryptionPromoDismissed(
    bool dismissed,
    SetCookieEncryptionPromoDismissedCallback callback) {
  pref_service_->SetBoolean(kGrowserCookieEncryptionPromoDismissed, dismissed);
  std::move(callback).Run();
}

void NewTabPageHandler::GetShowChatInput(GetShowChatInputCallback callback) {
  std::move(callback).Run(pref_service_->GetBoolean(
      brave_search_conversion::prefs::kShowNTPChatInput));
}

void NewTabPageHandler::SetShowChatInput(bool show_chat_input,
                                         SetShowChatInputCallback callback) {
  pref_service_->SetBoolean(brave_search_conversion::prefs::kShowNTPChatInput,
                            show_chat_input);
  std::move(callback).Run();
}

void NewTabPageHandler::GetSearchSuggestionsEnabled(
    GetSearchSuggestionsEnabledCallback callback) {
  std::move(callback).Run(
      pref_service_->GetBoolean(prefs::kSearchSuggestEnabled));
}

void NewTabPageHandler::SetSearchSuggestionsEnabled(
    bool enabled,
    SetSearchSuggestionsEnabledCallback callback) {
  pref_service_->SetBoolean(prefs::kSearchSuggestEnabled, enabled);
  std::move(callback).Run();
}

void NewTabPageHandler::GetSearchSuggestionsPromptDismissed(
    GetSearchSuggestionsPromptDismissedCallback callback) {
  std::move(callback).Run(
      pref_service_->GetBoolean(brave_search_conversion::prefs::kDismissed));
}

void NewTabPageHandler::SetSearchSuggestionsPromptDismissed(
    bool dismissed,
    SetSearchSuggestionsPromptDismissedCallback callback) {
  pref_service_->SetBoolean(brave_search_conversion::prefs::kDismissed,
                            dismissed);
  std::move(callback).Run();
}

void NewTabPageHandler::GetLastUsedSearchEngine(
    GetLastUsedSearchEngineCallback callback) {
  std::move(callback).Run(pref_service_->GetString(
      brave_search_conversion::prefs::kLastUsedNTPSearchEngine));
}

void NewTabPageHandler::SetLastUsedSearchEngine(
    const std::string& engine_host,
    SetLastUsedSearchEngineCallback callback) {
  pref_service_->SetString(
      brave_search_conversion::prefs::kLastUsedNTPSearchEngine, engine_host);
  std::move(callback).Run();
}

std::vector<mojom::SearchEngineInfoPtr>
NewTabPageHandler::BuildSearchEnginesList() {
  std::vector<mojom::SearchEngineInfoPtr> search_engines;
  for (auto template_url : template_url_service_->GetTemplateURLs()) {
    if (template_url->GetBuiltinEngineType() !=
        BuiltinEngineType::KEYWORD_MODE_PREPOPULATED_ENGINE) {
      continue;
    }
    const GURL url(template_url->GenerateSearchURL(
        template_url_service_->search_terms_data()));
    if (!url.is_valid() || !url.has_host()) {
      continue;
    }
    auto search_engine = mojom::SearchEngineInfo::New();
    search_engine->prepopulate_id = template_url->prepopulate_id();
    search_engine->host = url.host();
    search_engine->name = base::UTF16ToUTF8(template_url->short_name());
    search_engine->keyword = base::UTF16ToUTF8(template_url->keyword());
    search_engine->favicon_url = template_url->favicon_url().spec();
    search_engines.push_back(std::move(search_engine));
  }
  return search_engines;
}

void NewTabPageHandler::GetAvailableSearchEngines(
    GetAvailableSearchEnginesCallback callback) {
  // growser: on a fresh profile the first NTP can ask while the service is
  // still loading, and iterating a not-yet-loaded service answered an empty
  // list - the page showed no default engine and a generic placeholder
  // until the next tab. Wait for the load and answer from the real list.
  if (!template_url_service_->loaded()) {
    template_url_service_->Load();
    if (pending_search_engines_callbacks_.empty()) {
      // TemplateURLService does NOT notify TemplateURLServiceObserver of the
      // initial load (ChangeToLoadedState only fires on_loaded_callbacks_);
      // this is the API that fires.
      on_template_urls_loaded_ =
          template_url_service_->RegisterOnLoadedCallback(base::BindOnce(
              &NewTabPageHandler::OnTemplateURLServiceLoaded,
              weak_factory_.GetWeakPtr()));
    }
    pending_search_engines_callbacks_.push_back(std::move(callback));
    return;
  }
  std::move(callback).Run(BuildSearchEnginesList());
}

void NewTabPageHandler::OnTemplateURLServiceLoaded() {
  auto callbacks = std::move(pending_search_engines_callbacks_);
  pending_search_engines_callbacks_.clear();
  auto engines = BuildSearchEnginesList();
  for (auto& callback : callbacks) {
    // The list is shared; the renderer consumes it for the picker.
    std::vector<mojom::SearchEngineInfoPtr> engines_copy;
    engines_copy.reserve(engines.size());
    for (const auto& engine : engines) {
      engines_copy.push_back(engine.Clone());
    }
    std::move(callback).Run(std::move(engines_copy));
  }
}

void NewTabPageHandler::OpenSearch(const std::string& query,
                                   const std::string& engine,
                                   mojom::EventDetailsPtr details,
                                   OpenSearchCallback callback) {
  // GetTemplateURLForHost can resolve the Brave Search host to a starter pack
  // engine (@ask) because starter packs outrank other engines on host
  // collisions, so look up the Brave engine by its unique keyword instead.
  const bool is_brave = engine == kBraveSearchHost;
  TemplateURL* template_url =
      is_brave ? template_url_service_->GetTemplateURLForKeyword(
                     TemplateURLPrepopulateData::brave_search.keyword)
               : template_url_service_->GetTemplateURLForHost(engine);
  if (!template_url) {
    std::move(callback).Run();
    return;
  }

  GURL search_url = template_url->GenerateSearchURL(
      template_url_service_->search_terms_data(), base::UTF8ToUTF16(query));

  if (is_brave) {
    auto* local_state = g_browser_process->local_state();
    search_url = brave_search::OverrideWithNewTabSource(
        search_url, local_state, brave_stats::IsFirstRun(local_state));
  }

  OpenGURL(search_url,
           ui::DispositionFromClick(false, details->alt_key, details->ctrl_key,
                                    details->meta_key, details->shift_key));

  std::move(callback).Run();
}

void NewTabPageHandler::OpenURLFromSearch(const std::string& url,
                                          mojom::EventDetailsPtr details,
                                          OpenURLFromSearchCallback callback) {
  OpenGURL(GURL(url),
           ui::DispositionFromClick(false, details->alt_key, details->ctrl_key,
                                    details->meta_key, details->shift_key));
  std::move(callback).Run();
}

void NewTabPageHandler::GetUrlFromSearchInput(
    const std::string& input,
    GetUrlFromSearchInputCallback callback) {
  AutocompleteInput autocomplete_input(
      base::UTF8ToUTF16(input), metrics::OmniboxEventProto::NTP_REALBOX,
      *scheme_classifier_,
      /*should_use_https_as_default_scheme=*/true);
  if (autocomplete_input.type() != metrics::OmniboxInputType::URL ||
      !autocomplete_input.canonicalized_url().is_valid()) {
    std::move(callback).Run(std::nullopt);
    return;
  }
  std::move(callback).Run(autocomplete_input.canonicalized_url().spec());
}

void NewTabPageHandler::SetDefaultSearchEngineAsBraveSearch(
    SetDefaultSearchEngineAsBraveSearchCallback callback) {
  if (auto* template_url =
          template_url_service_->GetTemplateURLForHost(kBraveSearchHost)) {
    template_url_service_->SetUserSelectedDefaultSearchProvider(template_url);
  }
  std::move(callback).Run();
}

void NewTabPageHandler::ReportSearchBoxHidden(
    ReportSearchBoxHiddenCallback callback) {
  new_tab_metrics_->ReportNTPSearchDefaultEngine(std::nullopt);
  std::move(callback).Run();
}

void NewTabPageHandler::ReportSearchEngineUsage(
    int64_t engine_prepopulate_id,
    ReportSearchEngineUsageCallback callback) {
  new_tab_metrics_->ReportNTPSearchDefaultEngine(engine_prepopulate_id);
  std::move(callback).Run();
}

void NewTabPageHandler::ReportSearchResultUsage(
    int64_t engine_prepopulate_id,
    ReportSearchResultUsageCallback callback) {
  new_tab_metrics_->ReportNTPSearchUsage(engine_prepopulate_id);
  if (brave_search_metrics_) {
    brave_search_metrics_->MaybeRecordNTPSearch(engine_prepopulate_id);
  }
  std::move(callback).Run();
}

void NewTabPageHandler::GetShowTopSites(GetShowTopSitesCallback callback) {
  std::move(callback).Run(top_sites_facade_->GetTopSitesVisible());
}

void NewTabPageHandler::SetShowTopSites(bool show_top_sites,
                                        SetShowTopSitesCallback callback) {
  top_sites_facade_->SetTopSitesVisible(show_top_sites);
  std::move(callback).Run();
}

void NewTabPageHandler::GetShowSponsoredSites(
    GetShowSponsoredSitesCallback callback) {
  std::move(callback).Run(IsSponsoredAdsEnabled(*pref_service_));
}

void NewTabPageHandler::SetShowSponsoredSites(
    bool show_sponsored_sites,
    SetShowSponsoredSitesCallback callback) {
  SetSponsoredAdsEnabled(*pref_service_, show_sponsored_sites);
  std::move(callback).Run();
}

void NewTabPageHandler::GetTopSitesListKind(
    GetTopSitesListKindCallback callback) {
  std::move(callback).Run(top_sites_facade_->GetListKind());
}

void NewTabPageHandler::SetTopSitesListKind(
    mojom::TopSitesListKind list_kind,
    SetTopSitesListKindCallback callback) {
  top_sites_facade_->SetListKind(list_kind);
  std::move(callback).Run();
}

void NewTabPageHandler::GetTopSites(GetTopSitesCallback callback) {
  top_sites_facade_->GetSites(std::move(callback));
}

void NewTabPageHandler::FetchPackTailIcon(const std::string& domain,
                                          FetchPackTailIconCallback callback) {
  // The page is a privileged context and must never reach the network
  // itself (lesson 59); this request runs here, in the browser process,
  // with no cookies and only the domain in the URL.
  static constexpr char kIconService[] = "https://icon.growser.org/icon";
  if (!re2::RE2::FullMatch(domain, "[a-z0-9.-]{3,253}") ||
      domain.find('.') == std::string::npos) {
    std::move(callback).Run(404, std::string());
    return;
  }

  auto request = std::make_unique<network::ResourceRequest>();
  request->url = GURL(base::StrCat(
      {kIconService, "?domain=", base::EscapeQueryParamValue(domain, true)}));
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;

  auto annotation = net::DefineNetworkTrafficAnnotation("growser_icon_tail", R"(
      semantics {
        sender: "Growser icon service"
        description:
          "The new tab board draws site tiles from an icon pack bundled "
          "with the browser. A domain the bundle does not know is asked of "
          "growser's own icon service once, so a tile drawn after this "
          "browser was released can still appear."
        trigger: "Opening a new tab whose board holds a site the bundled "
                 "icon pack does not cover."
        data: "The site's domain. No cookies or identifiers."
        destination: OTHER
        destination_other: "icon.growser.org"
      }
      policy {
        cookies_allowed: NO
        setting: "Cannot be disabled separately from the top sites board."
        policy_exception_justification: "Not implemented."
      })");

  auto loader = network::SimpleURLLoader::Create(std::move(request),
                                                 annotation);
  loader->SetTimeoutDuration(base::Seconds(15));
  auto* loader_ptr = loader.get();
  icon_loaders_.push_back(std::move(loader));
  auto held = std::prev(icon_loaders_.end());

  loader_ptr->DownloadToString(
      web_contents_->GetBrowserContext()
          ->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get(),
      base::BindOnce(&NewTabPageHandler::OnPackTailIconFetched,
                     weak_factory_.GetWeakPtr(), held, std::move(callback)),
      64 * 1024);
}

// Growser-190: the icon pack the browser has, handed to the page.
//
// The page ships a pack in its own bundle and uses it as the floor, so an
// empty answer here is not a failure - it is a browser that has nothing newer,
// which is every fresh install and every machine that never reaches us.
//
// Read off disk rather than fetched: a WebUI page is a privileged context and
// does not touch the network in this browser, and handing over the WHOLE pack
// keeps the property bundling was chosen for - the request says nothing about
// which sites are on anyone's board (growser#96).
void NewTabPageHandler::GetIconPack(GetIconPackCallback callback) {
  base::FilePath path;
  const auto& command_line = *base::CommandLine::ForCurrentProcess();
  if (command_line.HasSwitch(switches::kIconPackFile)) {
    path = command_line.GetSwitchValuePath(switches::kIconPackFile);
  }
  if (path.empty()) {
    // The component the updater installed, when one has arrived. It usually
    // has not on a fresh profile, and that is the ordinary case rather than a
    // failure - the page has the pack it was built with.
    path = icon_pack::InstalledIconPackPath();
  }
  if (path.empty()) {
    std::move(callback).Run(std::string());
    return;
  }

  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(
          [](const base::FilePath& path) {
            std::string contents;
            // A pack that cannot be read is an empty answer, not an error the
            // page has to reason about: it falls back to the bundled one,
            // which is the same path as having no component at all.
            if (!base::ReadFileToStringWithMaxSize(path, &contents,
                                                   kMaxIconPackBytes)) {
              LOG(ERROR) << "icon pack unreadable or too large: " << path;
              return std::string();
            }
            return contents;
          },
          path),
      base::BindOnce(&NewTabPageHandler::OnIconPackRead,
                     weak_factory_.GetWeakPtr(), std::move(callback)));
}

void NewTabPageHandler::OnIconPackRead(GetIconPackCallback callback,
                                       std::string pack_json) {
  std::move(callback).Run(std::move(pack_json));
}

void NewTabPageHandler::OnPackTailIconFetched(
    std::list<std::unique_ptr<network::SimpleURLLoader>>::iterator held,
    FetchPackTailIconCallback callback,
    std::optional<std::string> body) {
  auto* loader = held->get();
  int status = 0;
  if (loader->ResponseInfo() && loader->ResponseInfo()->headers) {
    status = loader->ResponseInfo()->headers->response_code();
  }
  icon_loaders_.erase(held);
  // A tile, a confirmed miss, or - anything else - a failure the page
  // may retry. Only 200 carries a body worth handing over.
  if (status == 200 && body && !body->empty()) {
    std::move(callback).Run(200, *body);
  } else {
    std::move(callback).Run(status == 404 ? 404 : 0, std::string());
  }
}

void NewTabPageHandler::AddCustomTopSite(const std::string& url,
                                         const std::string& title,
                                         AddCustomTopSiteCallback callback) {
  top_sites_facade_->AddCustomSite(url, title);
  std::move(callback).Run();
}

void NewTabPageHandler::UpdateCustomTopSite(
    const std::string& url,
    const std::string& new_url,
    const std::string& title,
    UpdateCustomTopSiteCallback callback) {
  top_sites_facade_->UpdateCustomSite(url, new_url, title);
  std::move(callback).Run();
}

void NewTabPageHandler::RemoveCustomTopSite(
    const std::string& url,
    RemoveCustomTopSiteCallback callback) {
  top_sites_facade_->RemoveCustomSite(url);
  std::move(callback).Run();
}

void NewTabPageHandler::UndoCustomTopSiteAction(
    UndoCustomTopSiteActionCallback callback) {
  top_sites_facade_->UndoCustomSiteAction();
  std::move(callback).Run();
}

void NewTabPageHandler::ExcludeMostVisitedTopSite(
    const std::string& url,
    ExcludeMostVisitedTopSiteCallback callback) {
  top_sites_facade_->ExcludeMostVisitedSite(url);
  std::move(callback).Run();
}

void NewTabPageHandler::IncludeMostVisitedTopSite(
    const std::string& url,
    IncludeMostVisitedTopSiteCallback callback) {
  top_sites_facade_->IncludeMostVisitedTopSite(url);
  std::move(callback).Run();
}

void NewTabPageHandler::RecordTopSiteClick(
    RecordTopSiteClickCallback callback) {
  if (navigation_source_metrics_) {
    bool is_custom =
        top_sites_facade_->GetListKind() == mojom::TopSitesListKind::kCustom;
    navigation_source_metrics_->RecordTopSiteNavigation(is_custom);
  }
  std::move(callback).Run();
}

void NewTabPageHandler::GetSponsoredSites(GetSponsoredSitesCallback callback) {
  sponsored_sites_facade_->GetSites(std::move(callback));
}

void NewTabPageHandler::SetCustomTopSitePosition(
    const std::string& url,
    int32_t position,
    SetCustomTopSitePositionCallback callback) {
  top_sites_facade_->SetCustomSitePosition(url, position);
  std::move(callback).Run();
}

void NewTabPageHandler::GetShowClock(GetShowClockCallback callback) {
  std::move(callback).Run(pref_service_->GetBoolean(kNewTabPageShowClock));
}

void NewTabPageHandler::SetShowClock(bool show_clock,
                                     SetShowClockCallback callback) {
  pref_service_->SetBoolean(kNewTabPageShowClock, show_clock);
  std::move(callback).Run();
}

void NewTabPageHandler::GetClockFormat(GetClockFormatCallback callback) {
  auto to_clock_format = [](const std::string& format_string) {
    if (format_string == "h12") {
      return mojom::ClockFormat::k12;
    } else if (format_string == "h24") {
      return mojom::ClockFormat::k24;
    } else {
      return mojom::ClockFormat::kAuto;
    }
  };

  std::move(callback).Run(
      to_clock_format(pref_service_->GetString(kNewTabPageClockFormat)));
}

void NewTabPageHandler::SetClockFormat(mojom::ClockFormat clock_format,
                                       SetClockFormatCallback callback) {
  auto stringify_format = [](mojom::ClockFormat format) {
    switch (format) {
      case mojom::ClockFormat::k12:
        return "h12";
      case mojom::ClockFormat::k24:
        return "h24";
      case mojom::ClockFormat::kAuto:
        return "";
    }
  };
  pref_service_->SetString(kNewTabPageClockFormat,
                           stringify_format(clock_format));
  std::move(callback).Run();
}

void NewTabPageHandler::GetShowShieldsStats(
    GetShowShieldsStatsCallback callback) {
  std::move(callback).Run(pref_service_->GetBoolean(kNewTabPageShowStats));
}

void NewTabPageHandler::SetShowShieldsStats(
    bool show_shields_stats,
    SetShowShieldsStatsCallback callback) {
  pref_service_->SetBoolean(kNewTabPageShowStats, show_shields_stats);
  std::move(callback).Run();
}

void NewTabPageHandler::GetShieldsStats(GetShieldsStatsCallback callback) {
  auto stats = mojom::ShieldsStats::New();
  stats->ads_blocked =
      pref_service_->GetUint64(brave_shields::prefs::kAdsBlocked) +
      pref_service_->GetUint64(brave_shields::prefs::kTrackersBlocked);
  stats->bandwidth_saved_bytes = pref_service_->GetUint64(
      brave_perf_predictor::prefs::kBandwidthSavedBytes);
  std::move(callback).Run(std::move(stats));
}

#if BUILDFLAG(ENABLE_BRAVE_TALK)
void NewTabPageHandler::GetShowTalkWidget(GetShowTalkWidgetCallback callback) {
  std::move(callback).Run(
      pref_service_->GetBoolean(brave_talk::prefs::kNewTabPageShowBraveTalk));
}

void NewTabPageHandler::SetShowTalkWidget(bool show_talk_widget,
                                          SetShowTalkWidgetCallback callback) {
  pref_service_->SetBoolean(brave_talk::prefs::kNewTabPageShowBraveTalk,
                            show_talk_widget);
  std::move(callback).Run();
}
#endif  // BUILDFLAG(ENABLE_BRAVE_TALK)

void NewTabPageHandler::GetShowRewardsWidget(
    GetShowRewardsWidgetCallback callback) {
  std::move(callback).Run(pref_service_->GetBoolean(kNewTabPageShowRewards));
}

void NewTabPageHandler::SetShowRewardsWidget(
    bool show_rewards_widget,
    SetShowRewardsWidgetCallback callback) {
  pref_service_->SetBoolean(kNewTabPageShowRewards, show_rewards_widget);
  std::move(callback).Run();
}

void NewTabPageHandler::GetShowVPNWidget(GetShowVPNWidgetCallback callback) {
  if (std::optional<std::string> pref_name = vpn_facade_->GetWidgetPrefName()) {
    std::move(callback).Run(pref_service_->GetBoolean(*pref_name));
  } else {
    std::move(callback).Run(false);
  }
}

void NewTabPageHandler::SetShowVPNWidget(bool show_vpn_widget,
                                         SetShowVPNWidgetCallback callback) {
  if (std::optional<std::string> pref_name = vpn_facade_->GetWidgetPrefName()) {
    pref_service_->SetBoolean(*pref_name, show_vpn_widget);
  }
  std::move(callback).Run();
}

void NewTabPageHandler::ReloadVPNPurchasedState(
    ReloadVPNPurchasedStateCallback callback) {
  vpn_facade_->ReloadPurchasedState();
  std::move(callback).Run();
}

void NewTabPageHandler::OpenVPNPanel(OpenVPNPanelCallback callback) {
  vpn_facade_->OpenPanel();
  std::move(callback).Run();
}

void NewTabPageHandler::OpenVPNAccountPage(
    brave_vpn::mojom::ManageURLType url_type,
    OpenVPNAccountPageCallback callback) {
  vpn_facade_->OpenAccountPage(url_type);
  std::move(callback).Run();
}

void NewTabPageHandler::ReportVPNWidgetUsage(
    ReportVPNWidgetUsageCallback callback) {
  vpn_facade_->RecordWidgetUsage();
  std::move(callback).Run();
}

void NewTabPageHandler::OnCustomBackgroundsSelected(
    ShowCustomBackgroundChooserCallback callback,
    std::vector<base::FilePath> paths) {
  // Before continuing, notify the caller of whether backgrounds were selected.
  // This allows the front-end to display a loading indicator while the save
  // operation is in progress.
  std::move(callback).Run(!paths.empty());

  if (!paths.empty()) {
    background_facade_->SaveCustomBackgrounds(std::move(paths),
                                              base::DoNothing());
  }
}

void NewTabPageHandler::OnUpdate(UpdateObserver::Source update_source) {
  if (!page_.is_bound()) {
    return;
  }
  switch (update_source) {
    case UpdateObserver::Source::kBackgrounds:
      page_->OnBackgroundsUpdated();
      break;
    case UpdateObserver::Source::kSearch:
      page_->OnSearchStateUpdated();
      break;
    case UpdateObserver::Source::kTopSites:
      page_->OnTopSitesUpdated();
      page_->OnSponsoredSitesUpdated();
      break;
    case UpdateObserver::Source::kClock:
      page_->OnClockStateUpdated();
      break;
    case UpdateObserver::Source::kShieldsStats:
      page_->OnShieldsStatsUpdated();
      break;
#if BUILDFLAG(ENABLE_BRAVE_TALK)
    case UpdateObserver::Source::kTalk:
      page_->OnTalkStateUpdated();
      break;
#endif
    case UpdateObserver::Source::kRewards:
      page_->OnRewardsStateUpdated();
      break;
    case UpdateObserver::Source::kVPN:
      page_->OnVPNStateUpdated();
      break;
  }
}

void NewTabPageHandler::OnSponsoredSitesUpdate() {
  if (page_.is_bound()) {
    page_->OnSponsoredSitesUpdated();
  }
}

void NewTabPageHandler::OpenGURL(const GURL& gurl,
                                 ui::mojom::WindowOpenDisposition disposition) {
  if (auto* tab = tabs::TabInterface::MaybeGetFromContents(
          base::to_address(web_contents_))) {
    tab->GetBrowserWindowInterface()->OpenGURL(gurl, disposition);
  }
}

}  // namespace brave_new_tab_page_refresh
