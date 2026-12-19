// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/growser_top_sites/site_key.h"

#include <string_view>

#include "base/strings/strcat.h"
#include "brave/components/growser_top_sites/service_hosts.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"

namespace growser_top_sites {

std::string SiteKey(const GURL& url) {
  if (!url.SchemeIsHTTPOrHTTPS()) {
    return std::string();
  }
  const std::string_view host = url.host();
  for (const auto& service : kServiceHosts) {
    if (host == service->host) {
      return std::string(host);
    }
  }
  // Empty for an IP address too.
  std::string domain = net::registry_controlled_domains::GetDomainAndRegistry(
      url, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  if (!domain.empty()) {
    return domain;
  }
  return url.has_port() ? base::StrCat({host, ":", url.port()})
                        : std::string(host);
}

}  // namespace growser_top_sites
