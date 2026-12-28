/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#ifndef BRAVE_BROWSER_GROWSER_CERT_HINT_SSL_H_
#define BRAVE_BROWSER_GROWSER_CERT_HINT_SSL_H_

#include "base/functional/callback_forward.h"
#include "net/base/net_errors.h"

class GURL;

namespace content {
class WebContents;
}

namespace net {
class SSLInfo;
}

namespace growser {

// growser#500: before the certificate error page is built, works out which
// "Browser protection" setting, if any, would let the site open, and records
// it for the page (growser_cert_hint). Runs |done| when that is known -
// at once, or after checking the chain against the system's roots on a
// background thread.
void PrepareCertHint(content::WebContents* web_contents,
                     net::Error cert_error,
                     const net::SSLInfo& ssl_info,
                     const GURL& request_url,
                     base::OnceClosure done);

}  // namespace growser

#endif  // BRAVE_BROWSER_GROWSER_CERT_HINT_SSL_H_
