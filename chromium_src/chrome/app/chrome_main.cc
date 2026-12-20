/* Copyright (c) 2021 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "build/build_config.h"
#if BUILDFLAG(IS_MAC)
#include "brave/app/growser_launch_security.h"
#endif

#include "brave/app/brave_main_delegate.h"

#include <chrome/app/chrome_main.cc>
