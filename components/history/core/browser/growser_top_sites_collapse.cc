// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/history/core/browser/growser_top_sites_collapse.h"

#include <algorithm>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "brave/components/growser_top_sites/site_key.h"
#include "components/url_formatter/url_formatter.h"
#include "url/gurl.h"

namespace history {

namespace {

std::u16string HostTitle(const GURL& url) {
  std::string_view host = url.host();
  if (base::StartsWith(host, "www.")) {
    host.remove_prefix(4);
  }
  return url_formatter::IDNToUnicode(host);
}

}  // namespace

void CollapseBySite(MostVisitedURLList& urls,
                    base::FunctionRef<bool(const GURL&)> is_blocked) {
  MostVisitedURLList sites;
  std::map<std::string, size_t> index_of_site;
  std::vector<bool> has_root_title;
  for (const MostVisitedURL& page : urls) {
    const std::string key = growser_top_sites::SiteKey(page.url);
    if (key.empty()) {
      sites.push_back(page);
      has_root_title.push_back(true);
      continue;
    }
    auto [entry, inserted] = index_of_site.try_emplace(key, sites.size());
    if (inserted) {
      MostVisitedURL site = page;
      site.url = page.url.GetWithEmptyPath();
      const bool is_root = site.url == page.url;
      site.title = is_root ? page.title : HostTitle(site.url);
      sites.push_back(std::move(site));
      has_root_title.push_back(is_root);
      continue;
    }
    MostVisitedURL& site = sites[entry->second];
    site.visit_count += page.visit_count;
    site.score += page.score;
    site.last_visit_time = std::max(site.last_visit_time, page.last_visit_time);
    if (!has_root_title[entry->second] && page.url == site.url) {
      site.title = page.title;
      has_root_title[entry->second] = true;
    }
  }
  std::erase_if(
      sites, [&](const MostVisitedURL& site) { return is_blocked(site.url); });
  std::ranges::stable_sort(sites, std::ranges::greater(),
                           &MostVisitedURL::score);
  urls = std::move(sites);
}

GURL BlockedSiteUrl(const GURL& url) {
  const std::string key = growser_top_sites::SiteKey(url);
  if (key.empty() || url != url.GetWithEmptyPath()) {
    return url;
  }
  return GURL(base::StrCat({"https://", key, "/"}));
}

}  // namespace history
