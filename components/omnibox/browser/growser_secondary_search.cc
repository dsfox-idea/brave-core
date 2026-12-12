/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/components/omnibox/browser/growser_secondary_search.h"

#include <string>
#include <utility>

#include "brave/components/search_engines/brave_search_engines_pref_names.h"
#include "brave/components/search_engines/secondary_search_engine.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "url/gurl.h"

namespace brave {
namespace {
constexpr char kSecondarySearchMatch[] = "Growser secondary search";
}

bool IsGrowserSecondarySearchMatch(const AutocompleteMatch& match) {
  return match.additional_info.contains(kSecondarySearchMatch);
}

void MarkGrowserSecondarySearchMatch(AutocompleteMatch& match) {
  match.RecordAdditionalInfo(kSecondarySearchMatch, "true");
}

std::optional<GrowserSecondarySearch> ResolveGrowserSecondarySearch(
    const PrefService* pref_service,
    const TemplateURLService* template_urls,
    std::u16string_view terms) {
  if (!template_urls || !pref_service ||
      !pref_service->FindPreference(prefs::kGrowserSecondarySearchEngine)) {
    return std::nullopt;
  }
  const auto& selection =
      pref_service->GetString(prefs::kGrowserSecondarySearchEngine);
  if (selection.empty()) {
    return std::nullopt;
  }

  const auto* engine = template_urls->GetTemplateURLForGUID(selection);
  if (!engine || !IsEligibleSecondarySearchEngine(*engine, *template_urls)) {
    return std::nullopt;
  }
  GURL url(engine->url_ref().ReplaceSearchTerms(
      TemplateURLRef::SearchTermsArgs(std::u16string(terms)),
      template_urls->search_terms_data()));
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return std::nullopt;
  }
  return GrowserSecondarySearch{engine->short_name(), std::move(url)};
}

}  // namespace brave
