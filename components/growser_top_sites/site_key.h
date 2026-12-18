// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_GROWSER_TOP_SITES_SITE_KEY_H_
#define BRAVE_COMPONENTS_GROWSER_TOP_SITES_SITE_KEY_H_

#include <string>

class GURL;

namespace growser_top_sites {

// The site a page belongs to in Most Visited (growser#462): the registrable
// domain, except for the hosts in service_hosts.json, IP addresses and hosts
// without a registrable domain, which are sites by themselves. Empty for a
// URL without a host.
std::string SiteKey(const GURL& url);

}  // namespace growser_top_sites

#endif  // BRAVE_COMPONENTS_GROWSER_TOP_SITES_SITE_KEY_H_
