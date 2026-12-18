// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/growser_top_sites/site_key.h"

#include <string_view>

#include "brave/components/growser_top_sites/service_hosts.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"

namespace growser_top_sites {

std::string SiteKey(const GURL& url) {
  if (!url.has_host()) {
    return std::string();
  }
  const std::string_view host = url.host();
  for (const auto& service : kServiceHosts) {
    if (host == service->host) {
      return std::string(host);
    }
  }
  if (url.HostIsIPAddress()) {
    return std::string(host);
  }
  std::string domain = net::registry_controlled_domains::GetDomainAndRegistry(
      url, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  return domain.empty() ? std::string(host) : domain;
}

}  // namespace growser_top_sites
