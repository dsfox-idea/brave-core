// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_BROWSER_EXTENSIONS_INSTALL_AUTH_INSTALL_AUTH_H_
#define BRAVE_BROWSER_EXTENSIONS_INSTALL_AUTH_INSTALL_AUTH_H_

#include <string>

#include "base/functional/callback.h"

#ifdef __OBJC__
@class LAContext;
@class NSString;
#endif

namespace extensions {
class Extension;
class PermissionSet;

namespace install_auth {

bool RequestsSensitiveAccess(const PermissionSet& requested,
                             const PermissionSet* previous);
bool RequiresTouchId(const Extension& candidate, const Extension* installed);

// Replies asynchronously on the calling sequence. The returned closure
// cancels an outstanding system prompt when the profile shuts down.
base::OnceClosure Authenticate(const Extension& candidate,
                               base::OnceCallback<void(bool)> reply);
std::u16string FailureMessage();

#ifdef __OBJC__
namespace internal {
base::OnceClosure AuthenticateWithContext(LAContext* context,
                                          NSString* reason,
                                          base::OnceCallback<void(bool)> reply);
}  // namespace internal
#endif

}  // namespace install_auth
}  // namespace extensions

#endif  // BRAVE_BROWSER_EXTENSIONS_INSTALL_AUTH_INSTALL_AUTH_H_
