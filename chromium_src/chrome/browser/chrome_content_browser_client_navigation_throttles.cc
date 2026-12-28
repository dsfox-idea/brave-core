/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#500: the certificate error page names the "Browser protection"
// setting that would let the site open. Which one, if any, is worked out
// before the page is built - see brave/browser/growser_cert_hint_ssl.h.

#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/weak_ptr.h"
#include "brave/browser/growser_cert_hint_ssl.h"
#include "components/security_interstitials/content/ssl_error_handler.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/web_contents.h"
#include "net/ssl/ssl_info.h"
#include "url/gurl.h"

namespace {
void GrowserHandleSSLError(
    content::WebContents* web_contents,
    net::Error cert_error,
    const net::SSLInfo& ssl_info,
    const GURL& request_url,
    std::optional<content::OpenURLParams> open_url_params,
    SSLErrorHandler::BlockingPageReadyCallback blocking_page_ready_callback);
}  // namespace

#define BRAVE_HANDLE_SSL_ERROR_WRAPPER GrowserHandleSSLError

#include <chrome/browser/chrome_content_browser_client_navigation_throttles.cc>

#undef BRAVE_HANDLE_SSL_ERROR_WRAPPER

namespace {

void GrowserHandleSSLError(
    content::WebContents* web_contents,
    net::Error cert_error,
    const net::SSLInfo& ssl_info,
    const GURL& request_url,
    std::optional<content::OpenURLParams> open_url_params,
    SSLErrorHandler::BlockingPageReadyCallback blocking_page_ready_callback) {
  growser::PrepareCertHint(
      web_contents, cert_error, ssl_info, request_url,
      base::BindOnce(
          [](base::WeakPtr<content::WebContents> web_contents,
             net::Error cert_error, const net::SSLInfo& ssl_info,
             const GURL& request_url,
             std::optional<content::OpenURLParams> open_url_params,
             SSLErrorHandler::BlockingPageReadyCallback
                 blocking_page_ready_callback) {
            // The tab closed or the user moved on while the system's roots
            // were asked. The callback is bound to the navigation's throttle,
            // so it is cancelled once the navigation is gone; a handler set
            // up now would sit on the next navigation.
            if (!web_contents || blocking_page_ready_callback.IsCancelled()) {
              return;
            }
            HandleSSLErrorWrapper(web_contents.get(), cert_error, ssl_info,
                                  request_url, std::move(open_url_params),
                                  std::move(blocking_page_ready_callback));
          },
          web_contents->GetWeakPtr(), cert_error, ssl_info, request_url,
          std::move(open_url_params), std::move(blocking_page_ready_callback)));
}

}  // namespace
