// Copyright (c) 2025 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_STATIC_REDIRECT_HELPER_STATIC_REDIRECT_HELPER_H_
#define BRAVE_COMPONENTS_STATIC_REDIRECT_HELPER_STATIC_REDIRECT_HELPER_H_

#include "url/gurl.h"

namespace brave {

inline constexpr char kSafeBrowsingTestingEndpoint[] = "test.safebrowsing.com";

void StaticRedirectHelper(const GURL& request_url, GURL* new_url);

void SetSafeBrowsingEndpointForTesting(bool testing);

// Growser-gh61: the icon of |page_url|'s site, asked of our backend's
// faviconV2 proxy (growser#45) - never of Google directly, which would learn
// the site. Empty
// when no redirector is built in or |page_url| is not http(s): then no icon,
// rather than a request to Google.
GURL GetProxiedFaviconURL(const GURL& page_url);

}  // namespace brave

#endif  // BRAVE_COMPONENTS_STATIC_REDIRECT_HELPER_STATIC_REDIRECT_HELPER_H_
