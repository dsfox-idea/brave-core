/* Copyright (c) 2021 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMPONENTS_TRANSLATE_CORE_COMMON_BRAVE_TRANSLATE_CONSTANTS_H_
#define BRAVE_COMPONENTS_TRANSLATE_CORE_COMMON_BRAVE_TRANSLATE_CONSTANTS_H_

#include "brave/components/translate/core/common/buildflags.h"

namespace translate {

// Select the origin and resource paths together so page text and scripts go
// to the same configured provider.
#if BUILDFLAG(USE_BRAVE_TRANSLATE_BACKEND)
inline constexpr char kBraveTranslateOrigin[] = "https://translate.brave.com";
inline constexpr char kBraveTranslateScriptURL[] =
    "https://translate.brave.com/static/v1/element.js";
inline constexpr char kBraveTranslateStaticPath[] = "/static/v1/";
#else
inline constexpr char kBraveTranslateOrigin[] = "https://backend.growser.org";
inline constexpr char kBraveTranslateScriptURL[] =
    "https://backend.growser.org/translate/static/v1/element.js";
inline constexpr char kBraveTranslateStaticPath[] = "/translate/static/v1/";
#endif  // BUILDFLAG(USE_BRAVE_TRANSLATE_BACKEND)

}  // namespace translate

#endif  // BRAVE_COMPONENTS_TRANSLATE_CORE_COMMON_BRAVE_TRANSLATE_CONSTANTS_H_
