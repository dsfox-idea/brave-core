/* Copyright (c) 2025 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "components/regional_capabilities/regional_capabilities_utils.h"

#include "base/check.h"
#include <algorithm>

#include "base/check_op.h"
#include "base/containers/fixed_flat_map.h"
#include "base/containers/flat_map.h"
#include "base/containers/map_util.h"
#include "base/containers/span.h"
#include "brave/components/search_engines/brave_prepopulated_engines.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/search_engines_pref_names.h"

// Use Brave's lists of per-country engines.
#define GetPrepopulatedEngines GetPrepopulatedEngines_UnUsed
#include <components/regional_capabilities/regional_capabilities_utils.cc>
#undef GetPrepopulatedEngines

namespace regional_capabilities {

namespace {

// ****************************************************************************
// IMPORTANT! If you make changes to any of the search engine mappings below,
// it's critical to also increment the value `kBraveCurrentDataVersion` in
// `brave/components/search_engines/brave_prepopulated_engines.h`.
// ****************************************************************************

// Default order in which engines will appear in the UI.
// LINT.IfChange
constexpr TemplateURLPrepopulateData::BravePrepopulatedEngineID
    kBraveEnginesDefault[] = {
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_GOOGLE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_QWANT,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BING,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_STARTPAGE,
};
// LINT.ThenChange(//brave/components/search_engines/brave_prepopulated_engines.h:kBraveCurrentDataVersion)

// Variations of the order / default options by country.
// LINT.IfChange
constexpr TemplateURLPrepopulateData::BravePrepopulatedEngineID
    kBraveEnginesWithEcosia[] = {
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_GOOGLE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_QWANT,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BING,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_STARTPAGE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_ECOSIA,
};
// LINT.ThenChange(//brave/components/search_engines/brave_prepopulated_engines.h:kBraveCurrentDataVersion)

// LINT.IfChange
constexpr TemplateURLPrepopulateData::BravePrepopulatedEngineID
    kBraveEnginesWithYandex[] = {
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_GOOGLE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_QWANT,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BING,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_STARTPAGE,
};
// LINT.ThenChange(//brave/components/search_engines/brave_prepopulated_engines.h:kBraveCurrentDataVersion)

// LINT.IfChange
constexpr TemplateURLPrepopulateData::BravePrepopulatedEngineID
    kBraveEnginesDE[] = {
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO_DE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_QWANT,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_GOOGLE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BING,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_STARTPAGE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_ECOSIA,
};
// LINT.ThenChange(//brave/components/search_engines/brave_prepopulated_engines.h:kBraveCurrentDataVersion)

// LINT.IfChange
constexpr TemplateURLPrepopulateData::BravePrepopulatedEngineID
    kBraveEnginesFR[] = {
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_QWANT,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_GOOGLE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BING,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_STARTPAGE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_ECOSIA,
};
// LINT.ThenChange(//brave/components/search_engines/brave_prepopulated_engines.h:kBraveCurrentDataVersion)

// LINT.IfChange
constexpr TemplateURLPrepopulateData::BravePrepopulatedEngineID
    kBraveEnginesAUIE[] = {
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO_AU_NZ_IE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_GOOGLE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_QWANT,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BING,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_STARTPAGE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_ECOSIA,
};
// LINT.ThenChange(//brave/components/search_engines/brave_prepopulated_engines.h:kBraveCurrentDataVersion)

// LINT.IfChange
constexpr TemplateURLPrepopulateData::BravePrepopulatedEngineID
    kBraveEnginesJP[] = {
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YAHOO_JP,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_GOOGLE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_QWANT,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BING,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_STARTPAGE,
};
// LINT.ThenChange(//brave/components/search_engines/brave_prepopulated_engines.h:kBraveCurrentDataVersion)

// LINT.IfChange
constexpr TemplateURLPrepopulateData::BravePrepopulatedEngineID
    kBraveEnginesKR[] = {
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_NAVER,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DAUM,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_GOOGLE,
};
// LINT.ThenChange(//brave/components/search_engines/brave_prepopulated_engines.h:kBraveCurrentDataVersion)

// LINT.IfChange
constexpr TemplateURLPrepopulateData::BravePrepopulatedEngineID
    kBraveEnginesNZ[] = {
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO_AU_NZ_IE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_GOOGLE,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_QWANT,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BING,
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_STARTPAGE,
};
// LINT.ThenChange(//brave/components/search_engines/brave_prepopulated_engines.h:kBraveCurrentDataVersion)

// A map to keep track of a full list of default engines for countries
// that don't use the default list.
// LINT.IfChange
constexpr auto kDefaultEnginesByCountryIdMap = base::MakeFixedFlatMap<
    country_codes::CountryId,
    base::span<const TemplateURLPrepopulateData::BravePrepopulatedEngineID>>(
    {{country_codes::CountryId("AM"), kBraveEnginesWithYandex},
     {country_codes::CountryId("AT"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("AU"), kBraveEnginesAUIE},
     {country_codes::CountryId("AZ"), kBraveEnginesWithYandex},
     {country_codes::CountryId("BE"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("BY"), kBraveEnginesWithYandex},
     {country_codes::CountryId("CA"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("CH"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("DE"), kBraveEnginesDE},
     {country_codes::CountryId("DK"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("ES"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("FI"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("FR"), kBraveEnginesFR},
     {country_codes::CountryId("GB"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("GR"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("HU"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("IE"), kBraveEnginesAUIE},
     {country_codes::CountryId("IT"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("JP"), kBraveEnginesJP},
     {country_codes::CountryId("KG"), kBraveEnginesWithYandex},
     {country_codes::CountryId("KR"), kBraveEnginesKR},
     {country_codes::CountryId("KZ"), kBraveEnginesWithYandex},
     {country_codes::CountryId("LU"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("MD"), kBraveEnginesWithYandex},
     {country_codes::CountryId("NL"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("NO"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("NZ"), kBraveEnginesNZ},
     {country_codes::CountryId("PT"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("RU"), kBraveEnginesWithYandex},
     {country_codes::CountryId("SE"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("TJ"), kBraveEnginesWithYandex},
     {country_codes::CountryId("TM"), kBraveEnginesWithYandex},
     {country_codes::CountryId("US"), kBraveEnginesWithEcosia},
     {country_codes::CountryId("UZ"), kBraveEnginesWithYandex}});
// LINT.ThenChange(//brave/components/search_engines/brave_prepopulated_engines.h:kBraveCurrentDataVersion)

// Builds a vector of PrepulatedEngine objects from the given array of
// |engine_ids|.
std::vector<raw_ptr<const TemplateURLPrepopulateData::PrepopulatedEngine>>
GetEnginesFromEngineIDs(
    base::span<const TemplateURLPrepopulateData::BravePrepopulatedEngineID>
        engine_ids) {
  std::vector<raw_ptr<const TemplateURLPrepopulateData::PrepopulatedEngine>>
      engines;
  for (TemplateURLPrepopulateData::BravePrepopulatedEngineID engine_id :
       engine_ids) {
    const auto* engine = base::FindPtrOrNull(
        TemplateURLPrepopulateData::kBraveEngines, engine_id);
    CHECK(engine);
    engines.push_back(engine);
  }
  return engines;
}

// Uses brave_engines_XX localized arrays of engine IDs instead of Chromium's
// localized arrays of PrepopulatedEngines to construct the vector of
// TemplateURLData.
std::vector<raw_ptr<const TemplateURLPrepopulateData::PrepopulatedEngine>>
GetBravePrepopulatedEnginesForCountryID(country_codes::CountryId country_id) {
  base::span<const TemplateURLPrepopulateData::BravePrepopulatedEngineID>
      brave_engine_ids = kBraveEnginesDefault;

  // Check for a per-country override of this list
  const auto* country_engines =
      base::FindOrNull(kDefaultEnginesByCountryIdMap, country_id);
  if (country_engines) {
    brave_engine_ids = *country_engines;
  }
  DCHECK_GT(brave_engine_ids.size(), 0ul);

  // growser: Yandex is the search default in every region (#18), so it has to
  // appear in every country list - otherwise the fallback returns Brave.
  std::vector<TemplateURLPrepopulateData::BravePrepopulatedEngineID> engine_ids(
      brave_engine_ids.begin(), brave_engine_ids.end());
  if (std::find(engine_ids.begin(), engine_ids.end(),
                TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX) ==
      engine_ids.end()) {
    engine_ids.insert(
        engine_ids.begin(),
        TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX);
  }
  // Make Perplexity selectable in every region without changing the first
  // engine, which controls the primary search default.
  engine_ids.push_back(
      TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_PERPLEXITY);

  // Build a vector PrepopulatedEngines from
  // TemplateURLPrepopulateData::BravePrepopulatedEngineIDs.
  std::vector<raw_ptr<const TemplateURLPrepopulateData::PrepopulatedEngine>>
      engines = GetEnginesFromEngineIDs(engine_ids);
  DCHECK(engines.size() == engine_ids.size());

  return engines;
}

// A versioned map tracking the singular default search engine per-country.
//
// When a profile is created, the current value for `kBraveCurrentDataVersion`
// in `//brave/components/search_engines/brave_prepopulated_engines.h`
// is stored as a profile preference.
//
// See:
// - `SetDefaultSearchVersion` in `//brave/browser/profiles/profile_util.cc`
// - `//brave/browser/profiles/brave_profile_manager.cc` where it is called
//
// If that person resets the profile using brave://settings/reset, we need to
// set the default search engine back to what it was when the profile was
// originally created. This way, a person doesn't get a new unexpected default
// when they reset the profile; it goes back to the original value.
// growser: no longer called - GetDefaultEngine always returns Yandex (#18).
// The definition stays (the versioned maps) and is marked possibly unused.
[[maybe_unused]] TemplateURLPrepopulateData::BravePrepopulatedEngineID
GetDefaultSearchEngine(country_codes::CountryId country_id, int version) {
  // LINT.IfChange
  const TemplateURLPrepopulateData::BravePrepopulatedEngineID default_v6 =
      TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_GOOGLE;
  static constexpr auto kContentV6 = base::MakeFixedFlatMap<
      country_codes::CountryId,
      TemplateURLPrepopulateData::BravePrepopulatedEngineID>({
      {country_codes::CountryId("AU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO_AU_NZ_IE},
      {country_codes::CountryId("DE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO_DE},
      {country_codes::CountryId("FR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_QWANT},
      {country_codes::CountryId("IE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO_AU_NZ_IE},
      {country_codes::CountryId("NZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO_AU_NZ_IE},
  });
  static constexpr auto kContentV8 = base::MakeFixedFlatMap<
      country_codes::CountryId,
      TemplateURLPrepopulateData::BravePrepopulatedEngineID>({
      {country_codes::CountryId("AM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("AU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO_AU_NZ_IE},
      {country_codes::CountryId("AZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("BY"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("DE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO_DE},
      {country_codes::CountryId("FR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_QWANT},
      {country_codes::CountryId("IE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO_AU_NZ_IE},
      {country_codes::CountryId("KG"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("KZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MD"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("NZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_DUCKDUCKGO_AU_NZ_IE},
      {country_codes::CountryId("RU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TJ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("UZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
  });
  static constexpr auto kContentV16 = base::MakeFixedFlatMap<
      country_codes::CountryId,
      TemplateURLPrepopulateData::BravePrepopulatedEngineID>({
      {country_codes::CountryId("AM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("AZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("BY"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("FR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_QWANT},
      {country_codes::CountryId("KG"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("KZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MD"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("RU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TJ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("UZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
  });
  static constexpr auto kContentV17 = base::MakeFixedFlatMap<
      country_codes::CountryId,
      TemplateURLPrepopulateData::BravePrepopulatedEngineID>({
      {country_codes::CountryId("AM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("AZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("BY"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("CA"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("DE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("FR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("GB"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("KG"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("KZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MD"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("RU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TJ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("US"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("UZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
  });

  static constexpr auto kContentV20 = base::MakeFixedFlatMap<
      country_codes::CountryId,
      TemplateURLPrepopulateData::BravePrepopulatedEngineID>({
      {country_codes::CountryId("AM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("AT"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("BY"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("CA"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("DE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("ES"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("FR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("GB"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("KG"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("KZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MD"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MX"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("RU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TJ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("US"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("UZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
  });

  static constexpr auto kContentV21 = base::MakeFixedFlatMap<
      country_codes::CountryId,
      TemplateURLPrepopulateData::BravePrepopulatedEngineID>({
      {country_codes::CountryId("AM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("AR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AT"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("BR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("BY"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("CA"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("DE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("ES"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("FR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("GB"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("KG"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("KZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MD"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MX"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("RU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TJ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("US"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("UZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
  });
  static constexpr auto kContentV22 = base::MakeFixedFlatMap<
      country_codes::CountryId,
      TemplateURLPrepopulateData::BravePrepopulatedEngineID>({
      {country_codes::CountryId("AM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("AR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AT"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("BR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("BY"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("CA"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("DE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("ES"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("FR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("GB"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("IN"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("KG"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("KZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MD"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MX"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("RU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TJ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("US"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("UZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
  });
  static constexpr auto kContentV25 = base::MakeFixedFlatMap<
      country_codes::CountryId,
      TemplateURLPrepopulateData::BravePrepopulatedEngineID>({
      {country_codes::CountryId("AM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("AR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AT"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("BR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("BY"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("CA"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("DE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("ES"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("FR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("GB"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("IN"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("KG"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("KR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_NAVER},
      {country_codes::CountryId("KZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MD"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MX"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("RU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TJ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("US"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("UZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
  });
  // Updated default for IT.
  static constexpr auto kContentV26 = base::MakeFixedFlatMap<
      country_codes::CountryId,
      TemplateURLPrepopulateData::BravePrepopulatedEngineID>({
      {country_codes::CountryId("AM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("AR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AT"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("BR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("BY"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("CA"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("DE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("ES"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("FR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("GB"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("IN"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("IT"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("KG"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("KR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_NAVER},
      {country_codes::CountryId("KZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MD"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MX"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("RU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TJ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("US"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("UZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
  });
  // Updated default for AU.
  static constexpr auto kContentV30 = base::MakeFixedFlatMap<
      country_codes::CountryId,
      TemplateURLPrepopulateData::BravePrepopulatedEngineID>({
      {country_codes::CountryId("AM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("AR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AT"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("BR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("BY"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("CA"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("DE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("ES"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("FR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("GB"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("IN"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("IT"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("KG"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("KR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_NAVER},
      {country_codes::CountryId("KZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MD"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MX"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("RU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TJ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("US"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("UZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
  });

  // Updated default for JP.
  static constexpr auto kContentV31 = base::MakeFixedFlatMap<
      country_codes::CountryId,
      TemplateURLPrepopulateData::BravePrepopulatedEngineID>({
      {country_codes::CountryId("AM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("AR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AT"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("AZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("BR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("BY"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("CA"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("DE"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("ES"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("FR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("GB"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("IN"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("IT"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("JP"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YAHOO_JP},
      {country_codes::CountryId("KG"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("KR"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_NAVER},
      {country_codes::CountryId("KZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MD"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("MX"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("RU"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TJ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("TM"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
      {country_codes::CountryId("US"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_BRAVE},
      {country_codes::CountryId("UZ"),
       TemplateURLPrepopulateData::PREPOPULATED_ENGINE_ID_YANDEX},
  });
  // LINT.ThenChange(//brave/components/search_engines/brave_prepopulated_engines.h:kBraveCurrentDataVersion)

  const TemplateURLPrepopulateData::BravePrepopulatedEngineID* content;

  if (version > 30) {
    content = base::FindOrNull(kContentV31, country_id);
  } else if (version > 29) {
    content = base::FindOrNull(kContentV30, country_id);
  } else if (version > 25) {
    content = base::FindOrNull(kContentV26, country_id);
  } else if (version > 24) {
    content = base::FindOrNull(kContentV25, country_id);
  } else if (version > 21) {
    content = base::FindOrNull(kContentV22, country_id);
  } else if (version > 20) {
    content = base::FindOrNull(kContentV21, country_id);
  } else if (version > 19) {
    content = base::FindOrNull(kContentV20, country_id);
  } else if (version > 16) {
    content = base::FindOrNull(kContentV17, country_id);
  } else if (version > 15) {
    content = base::FindOrNull(kContentV16, country_id);
  } else if (version > 7) {
    content = base::FindOrNull(kContentV8, country_id);
  } else {
    content = base::FindOrNull(kContentV6, country_id);
  }

  if (!content) {
    return default_v6;
  }
  return *content;
}

}  // namespace

std::vector<raw_ptr<const TemplateURLPrepopulateData::PrepopulatedEngine>>
GetPrepopulatedEngines(CountryId country_id,
                       PrefService& prefs,
                       SearchEngineListType search_engine_list_type) {
  return GetBravePrepopulatedEnginesForCountryID(country_id);
}

TemplateURLPrepopulateData::BravePrepopulatedEngineID GetDefaultEngine(
    CountryId country_id,
    PrefService& prefs) {
  // growser: the default is the first engine of the country's own list, which
  // is DuckDuckGo everywhere. Naming DuckDuckGo directly would be wrong for the
  // regions that carry a variant of it - Germany has DUCKDUCKGO_DE, Australia,
  // New Zealand and Ireland share DUCKDUCKGO_AU_NZ_IE - and an engine that is
  // not in the country's list makes the fallback pick something else entirely.
  // Reading the head of the list keeps one source of truth: the lists above.
  base::span<const TemplateURLPrepopulateData::BravePrepopulatedEngineID>
      engine_ids = kBraveEnginesDefault;
  if (const auto* country_engines =
          base::FindOrNull(kDefaultEnginesByCountryIdMap, country_id)) {
    engine_ids = *country_engines;
  }
  CHECK(!engine_ids.empty());
  return engine_ids.front();
}

}  // namespace regional_capabilities
