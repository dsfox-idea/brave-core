/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_SEARCH_ENGINES_SECONDARY_SEARCH_ENGINE_H_
#define BRAVE_COMPONENTS_SEARCH_ENGINES_SECONDARY_SEARCH_ENGINE_H_

#include <string>
#include "base/no_destructor.h"
#include "brave/components/search_engines/brave_prepopulated_engines.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_service.h"
#include "url/gurl.h"

namespace brave {

inline const std::string& GetDefaultSecondarySearchEngineGUID() {
  static const base::NoDestructor<std::string> guid([] {
    TemplateURLData data;
    data.prepopulate_id =
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_PERPLEXITY;
    data.GenerateSyncGUID();
    return data.sync_guid;
  }());
  return *guid;
}

// The secondary row can only navigate to a GET search URL for an active
// engine. Apply the same eligibility rule in the settings picker and omnibox.
inline bool IsEligibleSecondarySearchEngine(
    const TemplateURL& engine,
    const TemplateURLService& service) {
  const auto& terms_data = service.search_terms_data();
  const auto* primary = service.GetDefaultSearchProvider();
  if (primary && engine.url() == primary->url() &&
      engine.search_url_post_params() == primary->search_url_post_params()) {
    return false;
  }
  if (engine.sync_guid().empty() ||
      (engine.type() != TemplateURL::NORMAL &&
       engine.type() != TemplateURL::LOCAL) ||
      engine.prepopulate_id() ==
          TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE_TOR ||
      !engine.CanBeUsedForKeywordMatching() ||
      !engine.SupportsReplacement(terms_data) ||
      engine.url_ref().UsesPOSTMethod(terms_data)) {
    return false;
  }
  const GURL url = engine.GenerateSearchURL(terms_data);
  return url.is_valid() && url.SchemeIsHTTPOrHTTPS();
}

}  // namespace brave

#endif  // BRAVE_COMPONENTS_SEARCH_ENGINES_SECONDARY_SEARCH_ENGINE_H_
