/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_OMNIBOX_BROWSER_GROWSER_SECONDARY_SEARCH_H_
#define BRAVE_COMPONENTS_OMNIBOX_BROWSER_GROWSER_SECONDARY_SEARCH_H_

#include <optional>
#include <string>
#include <string_view>

#include "url/gurl.h"

struct AutocompleteMatch;
class PrefService;
class TemplateURLService;

namespace brave {

bool IsGrowserSecondarySearchMatch(const AutocompleteMatch& match);
struct GrowserSecondarySearch {
  std::u16string engine_name;
  GURL destination;
};
std::optional<GrowserSecondarySearch> ResolveGrowserSecondarySearch(
    const PrefService* prefs,
    const TemplateURLService* template_urls,
    std::u16string_view terms);
void MarkGrowserSecondarySearchMatch(AutocompleteMatch& match);

}  // namespace brave

#endif  // BRAVE_COMPONENTS_OMNIBOX_BROWSER_GROWSER_SECONDARY_SEARCH_H_
