/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_COMMON_GROWSER_ORIGIN_TRIALS_H_
#define BRAVE_COMMON_GROWSER_ORIGIN_TRIALS_H_

namespace growser {

// Brave's origin-trial keys, which start-up puts on the command line
// (BraveMainDelegate). growser#499: strict launch protection holds the main
// profile to them, so it lives where the switch gate can read it too.
inline constexpr char kBraveOriginTrialsPublicKey[] =
    "bYUKPJoPnCxeNvu72j4EmPuK7tr1PAC7SHh8ld9Mw3E=,"
    "fMS4mpO6buLQ/QMd+zJmxzty/VQ6B1EUZqoCU04zoRU=";

}  // namespace growser

#endif  // BRAVE_COMMON_GROWSER_ORIGIN_TRIALS_H_
