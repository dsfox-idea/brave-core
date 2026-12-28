/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#500: the certificate error page names "Trust certificates installed
// in the system" only when trusting them would let the site open.

#include <string>
#include <tuple>

#include "base/functional/bind.h"
#include "brave/components/growser_cert_hint/cert_hint.h"
#include "chrome/browser/interstitials/security_interstitial_page_test_utils.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "components/grit/brave_components_strings.h"
#include "content/public/browser/web_contents.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "net/cert/x509_certificate.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/embedded_test_server.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/base/l10n/l10n_util.h"

namespace {

// The hint in the browser's own language: tests run in the system locale.
std::string Hint() {
  return l10n_util::GetStringUTF8(IDS_GROWSER_CERT_ERROR_SYSTEM_ROOTS);
}

}  // namespace

class GrowserCertHintBrowserTest : public InProcessBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    host_resolver()->AddRule("*", "127.0.0.1");
    net::EmbeddedTestServer::ServerCertificateConfig config;
    // A root nobody trusts: ERR_CERT_AUTHORITY_INVALID.
    config.root = net::EmbeddedTestServer::RootType::kUniqueRoot;
    config.dns_names = {"a.test", "b.test"};
    https_server_.SetSSLConfig(config);
    https_server_.AddDefaultHandlers();
    ASSERT_TRUE(https_server_.Start());
  }

  void TearDownOnMainThread() override {
    growser_cert_hint::SetSystemStoreCheckForTesting(
        growser_cert_hint::SystemStoreCheck());
    InProcessBrowserTest::TearDownOnMainThread();
  }

  // The error page's text for |host|, hidden details included.
  std::string ErrorPageText(const std::string& host) {
    content::WebContents* tab =
        browser()->tab_strip_model()->GetActiveWebContents();
    std::ignore = ui_test_utils::NavigateToURL(
        browser(), https_server_.GetURL(host, "/simple.html"));
    // IsShowingSSLInterstitial() looks for English text.
    EXPECT_TRUE(chrome_browser_interstitials::IsShowingInterstitial(tab));
    return content::EvalJs(tab, "document.body.textContent").ExtractString();
  }

  net::EmbeddedTestServer https_server_{net::EmbeddedTestServer::TYPE_HTTPS};
};

IN_PROC_BROWSER_TEST_F(GrowserCertHintBrowserTest,
                       NamesTheSystemSettingOnlyWhenItWouldHelp) {
  growser_cert_hint::SetSystemStoreCheckForTesting(base::BindRepeating(
      [](scoped_refptr<net::X509Certificate>, const std::string& host) {
        return host == "a.test";
      }));
  EXPECT_NE(std::string::npos, ErrorPageText("a.test").find(Hint()));
  EXPECT_EQ(std::string::npos, ErrorPageText("b.test").find(Hint()));
}
