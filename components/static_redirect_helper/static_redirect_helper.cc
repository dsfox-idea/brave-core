// Copyright (c) 2025 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/static_redirect_helper/static_redirect_helper.h"

#include <string_view>

#include "base/no_destructor.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "brave/components/constants/network_constants.h"
#include "brave/components/geolocation/brave_geolocation_buildflags.h"
#include "brave/components/safebrowsing/buildflags.h"
#include "extensions/common/url_pattern.h"
#include "url/url_constants.h"

namespace brave {

namespace {

bool g_safebrowsing_api_endpoint_for_testing_ = false;

std::string_view GetSafeBrowsingEndpoint() {
  if (g_safebrowsing_api_endpoint_for_testing_) {
    return kSafeBrowsingTestingEndpoint;
  }
  return BUILDFLAG(SAFEBROWSING_ENDPOINT);
}

}  // namespace

void SetSafeBrowsingEndpointForTesting(bool testing) {
  g_safebrowsing_api_endpoint_for_testing_ = testing;
}

void StaticRedirectHelper(const GURL& request_url, GURL* new_url) {
  GURL::Replacements replacements;
  static base::NoDestructor<URLPattern> geo_pattern(URLPattern::SCHEME_HTTPS,
                                                    kGeoLocationsPattern);
  static base::NoDestructor<URLPattern> safeBrowsing_pattern(
      URLPattern::SCHEME_HTTPS, kSafeBrowsingPrefix);

  // To-Do (@jumde) - Update the naming for the variables below
  // https://github.com/brave/brave-browser/issues/10314
  static base::NoDestructor<URLPattern> crlSet_pattern1(
      URLPattern::SCHEME_HTTP | URLPattern::SCHEME_HTTPS, kCRLSetPrefix1);
  static base::NoDestructor<URLPattern> crlSet_pattern2(
      URLPattern::SCHEME_HTTP | URLPattern::SCHEME_HTTPS, kCRLSetPrefix2);
  static base::NoDestructor<URLPattern> crlSet_pattern3(
      URLPattern::SCHEME_HTTP | URLPattern::SCHEME_HTTPS, kCRLSetPrefix3);
  static base::NoDestructor<URLPattern> crlSet_pattern4(
      URLPattern::SCHEME_HTTP | URLPattern::SCHEME_HTTPS, kCRLSetPrefix4);
  static base::NoDestructor<URLPattern> autofill_pattern(
      URLPattern::SCHEME_HTTPS, kAutofillPrefix);
  static base::NoDestructor<URLPattern> favicon_pattern(
      URLPattern::SCHEME_HTTPS, "https://t0.gstatic.com/faviconV2*");
  static base::NoDestructor<URLPattern> gvt1_pattern(
      URLPattern::SCHEME_HTTP | URLPattern::SCHEME_HTTPS, "*://*.gvt1.com/*");
  static base::NoDestructor<URLPattern> googleDl_pattern(
      URLPattern::SCHEME_HTTP | URLPattern::SCHEME_HTTPS,
      "*://dl.google.com/*");

  static base::NoDestructor<URLPattern> widevine_gvt1_pattern(
      URLPattern::SCHEME_HTTP | URLPattern::SCHEME_HTTPS, kWidevineGvt1Prefix);
  static base::NoDestructor<URLPattern> widevine_google_dl_pattern(
      URLPattern::SCHEME_HTTP | URLPattern::SCHEME_HTTPS,
      kWidevineGoogleDlPrefix);

  if (widevine_gvt1_pattern->MatchesURL(request_url) ||
      widevine_google_dl_pattern->MatchesURL(request_url)) {
    return;
  }

  if (geo_pattern->MatchesURL(request_url)) {
    *new_url = GURL(BUILDFLAG(GOOGLEAPIS_URL));
    return;
  }

  auto safebrowsing_endpoint = GetSafeBrowsingEndpoint();
  if (!safebrowsing_endpoint.empty() &&
      safeBrowsing_pattern->MatchesHost(request_url)) {
    replacements.SetHostStr(safebrowsing_endpoint);
    *new_url = request_url.ReplaceComponents(replacements);
    return;
  }

  // Growser-329: no redirect for the download and extension checks
  // (sb-ssl.google.com/.../download, safebrowsing.google.com/.../crx-list-info).
  // brave_block_safebrowsing_urls.cc blocks them, and a redirect here would
  // override that.

  // Payload downloads for components and the CRLSet. Also hardcoded to Brave's
  // redirector, so the update check could succeed while every download 403'd.
  // Empty means "do not redirect": the client fetches from Google's CDN.
  std::string_view redirector = BUILDFLAG(BRAVE_REDIRECTOR_ENDPOINT);
  if (!redirector.empty() &&
      (crlSet_pattern1->MatchesURL(request_url) ||
       crlSet_pattern2->MatchesURL(request_url) ||
       crlSet_pattern3->MatchesURL(request_url) ||
       crlSet_pattern4->MatchesURL(request_url) ||
       gvt1_pattern->MatchesURL(request_url) ||
       googleDl_pattern->MatchesURL(request_url))) {
    replacements.SetSchemeStr("https");
    replacements.SetHostStr(redirector);
    *new_url = request_url.ReplaceComponents(replacements);
    return;
  }

  // growser (#45): these two are the last redirects that pointed at Brave, and
  // both carry a signal about the user rather than about the product.
  //
  // The favicon one is the sharper of the two: Chromium's UI asks Google's
  // faviconV2 service for icons of sites in history, bookmarks and new-tab
  // tiles, so whoever answers it learns which sites a person keeps. Brave
  // proxies it so that Google does not - which for our users only moves the
  // knowledge to Brave. Autofill data is the same shape, quieter.
  //
  // Same treatment as the component updater (#41) and Safe Browsing (#42):
  // through our own backend, which keeps the feature working and takes both
  // Google and Brave out of it. The paths are preserved, so the Worker knows
  // which upstream a request belongs to.
  if (autofill_pattern->MatchesURL(request_url)) {
    replacements.SetSchemeStr("https");
    replacements.SetHostStr(BUILDFLAG(BRAVE_REDIRECTOR_ENDPOINT));
    *new_url = request_url.ReplaceComponents(replacements);
    return;
  }

  if (favicon_pattern->MatchesURL(request_url)) {
    replacements.SetHostStr(BUILDFLAG(BRAVE_REDIRECTOR_ENDPOINT));
    *new_url = request_url.ReplaceComponents(replacements);
    return;
  }






}

// Growser-gh61: one place for the proxied favicon URL - the Settings search
// engines page (#424) and the sidebar pins ask it, and both used to build it.
GURL GetProxiedFaviconURL(const GURL& page_url) {
  // Not constexpr: a compile-time empty() makes one branch unreachable-code
  // under -Werror.
  std::string_view favicons_proxy = BUILDFLAG(BRAVE_REDIRECTOR_ENDPOINT);
  if (favicons_proxy.empty() || !page_url.SchemeIsHTTPOrHTTPS()) {
    return GURL();
  }
  GURL origin = page_url.DeprecatedGetOriginAsURL();
  // Google's favicon server has no icon for www.google.com, only google.com.
  if (origin.host() == "www.google.com") {
    GURL::Replacements replacements;
    replacements.SetHostStr("google.com");
    origin = origin.ReplaceComponents(replacements);
  }
  return GURL(base::StrCat(
      {url::kHttpsScheme, url::kStandardSchemeSeparator, favicons_proxy,
       "/faviconV2?client=chrome&nfrp=2&check_seen=true&size=32&min_size=16"
       "&max_size=256&fallback_opts=TYPE,SIZE,URL&url=",
       base::EscapeQueryParamValue(origin.spec(), /*use_plus=*/false)}));
}

}  // namespace brave
