// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_COMPONENTS_HISTORY_CORE_BROWSER_GROWSER_TOP_SITES_COLLAPSE_H_
#define BRAVE_COMPONENTS_HISTORY_CORE_BROWSER_GROWSER_TOP_SITES_COLLAPSE_H_

#include "base/functional/function_ref.h"
#include "components/history/core/browser/history_types.h"

class GURL;

namespace history {

// Turns a list of pages, best first, into a list of sites (growser#462): the
// pages of one site (growser_top_sites::SiteKey) become one entry at the root
// of the best page's host, with the scores and visit counts added up and the
// latest visit time. The entry keeps the root page's title when the root is
// among the pages, and is otherwise titled with the host. A site whose root
// `is_blocked` drops out whole. The result is ordered by score again.
void CollapseBySite(MostVisitedURLList& urls,
                    base::FunctionRef<bool(const GURL&)> is_blocked);

// The address a removed site is remembered by. The entry of one site can sit
// at any of its roots, whichever page ranks best that day (https://lenta.ru/,
// https://www.lenta.ru/, http://lenta.ru/), so all of them map to one address
// and a removed site stays removed. Any other page maps to itself.
GURL BlockedSiteUrl(const GURL& url);

}  // namespace history

#endif  // BRAVE_COMPONENTS_HISTORY_CORE_BROWSER_GROWSER_TOP_SITES_COLLAPSE_H_
