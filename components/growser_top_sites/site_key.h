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
// domain, except for the hosts in service_hosts.json, which are sites by
// themselves, and for IP addresses and hosts without a registrable domain,
// where every port is a site: a router and a NAS are not one thing. Empty for
// anything but HTTP(S): the root of an extension, say, is not a page.
std::string SiteKey(const GURL& url);

}  // namespace growser_top_sites

#endif  // BRAVE_COMPONENTS_GROWSER_TOP_SITES_SITE_KEY_H_
