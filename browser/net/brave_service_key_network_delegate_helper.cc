/* Copyright (c) 2021 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "brave/browser/net/brave_service_key_network_delegate_helper.h"

#include <string>
#include <string_view>
#include <vector>

#include "base/containers/fixed_flat_set.h"
#include "base/no_destructor.h"
#include "brave/components/brave_rewards/core/buildflags/buildflags.h"
#include "brave/components/brave_search/common/buildflags/buildflags.h"
#include "brave/components/brave_service_keys/brave_service_key_utils.h"
#include "brave/components/constants/brave_services_key.h"
#include "brave/components/constants/network_constants.h"
#include "brave/components/update_client/buildflags.h"
#include "net/base/net_errors.h"
#include "net/http/http_request_headers.h"
#include "url/gurl.h"

#if BUILDFLAG(ENABLE_BRAVE_REWARDS)
#include "brave/brave_domains/urls.h"
#endif

namespace brave {

namespace {

constexpr char kBraveServiceSignatureHeader[] = "BraveServiceSignature";
constexpr auto kSearchDomains = base::MakeFixedFlatSet<std::string_view>(
    {"search.brave.com", "search.brave.software"});

}  // namespace

template <template <typename> class T>
int OnBeforeStartTransaction_BraveServiceKey(
    net::HttpRequestHeaders* headers,
    const ResponseCallback& next_callback,
    T<BraveRequestInfo> ctx) {
  static const base::NoDestructor<std::vector<std::string>> allowed_domains{{
      kExtensionUpdaterDomain,
      std::string(GURL(BUILDFLAG(UPDATER_DEV_ENDPOINT)).host()),
      std::string(GURL(BUILDFLAG(UPDATER_PROD_ENDPOINT)).host()),
// Gate3 is used by both Rewards and Wallet, but only Rewards OAuth requests
// go through this network delegate path. Wallet gate3 requests use
// APIRequestHelper which adds the services key explicitly.
#if BUILDFLAG(ENABLE_BRAVE_REWARDS)
      std::string(brave_domains::GetGate3URL().host()),
#endif
  }};

  const GURL& url = ctx->request_url();

  if (url.SchemeIs(url::kHttpsScheme)) {
    const bool is_search_domain = kSearchDomains.contains(url.host());
    // Growser-245: an empty key authenticates nothing, and sending it is not
    // free. The domains above come from the updater endpoints, and ours share
    // a host with our translate backend - so this put a BraveServicesKey
    // header on translate requests made by the PAGE. A custom header makes a
    // cross-origin request a CORS preflight, which the backend then has to
    // answer. Brave never meet this: their translate host is not one of their
    // updater hosts. Our key is "" (lesson 30) and our own backend does not
    // read it.
    const bool has_services_key =
        !std::string_view(BUILDFLAG(BRAVE_SERVICES_KEY)).empty();
    if (has_services_key &&
        (is_search_domain ||
         std::any_of(
             allowed_domains->begin(), allowed_domains->end(),
             [&url](const auto& domain) { return url.DomainIs(domain); }))) {
      headers->SetHeader(kBraveServicesKeyHeader,
                         BUILDFLAG(BRAVE_SERVICES_KEY));
    }
    // Growser-444: the same for the search signature - an HMAC under an
    // empty key proves nothing, and every search request carried one.
    const bool has_search_key =
        !std::string_view(BUILDFLAG(SERVICE_KEY_SEARCH)).empty();
    if (is_search_domain && has_search_key) {  // Growser-444
      const auto [_, signature] = brave_service_keys::GetAuthorizationHeader(
          BUILDFLAG(SERVICE_KEY_SEARCH), /*headers=*/{}, url, ctx->method(),
          {"(request-target)"});
      headers->SetHeader(kBraveServiceSignatureHeader, signature);
    }
  }
  return net::OK;
}

template int OnBeforeStartTransaction_BraveServiceKey<std::shared_ptr>(
    net::HttpRequestHeaders* headers,
    const ResponseCallback& next_callback,
    std::shared_ptr<BraveRequestInfo> ctx);

template int OnBeforeStartTransaction_BraveServiceKey<base::WeakPtr>(
    net::HttpRequestHeaders* headers,
    const ResponseCallback& next_callback,
    base::WeakPtr<BraveRequestInfo> ctx);

}  // namespace brave
