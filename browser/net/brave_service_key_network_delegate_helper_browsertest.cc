/* Copyright (c) 2021 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include <string>
#include <string_view>

#include "base/containers/map_util.h"
#include "brave/components/brave_search/common/buildflags/buildflags.h"  // Growser-444
#include "brave/components/constants/brave_services_key.h"
#include "brave/components/constants/network_constants.h"
#include "brave/components/update_client/buildflags.h"
#include "chrome/test/base/in_process_browser_test.h"
#include "chrome/test/base/ui_test_utils.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/browser_test_utils.h"
#include "content/public/test/content_mock_cert_verifier.h"
#include "content/public/test/test_utils.h"
#include "net/dns/mock_host_resolver.h"
#include "net/test/embedded_test_server/http_request.h"
#include "testing/gmock/include/gmock/gmock.h"

class BraveServiceKeyNetworkDelegateBrowserTest : public InProcessBrowserTest {
 public:
  BraveServiceKeyNetworkDelegateBrowserTest()
      : https_server_(net::EmbeddedTestServer::TYPE_HTTPS) {}

  void SetUpOnMainThread() override {
    InProcessBrowserTest::SetUpOnMainThread();
    mock_cert_verifier_.mock_cert_verifier()->set_default_result(net::OK);
    host_resolver()->AddRule("*", "127.0.0.1");

    https_server_.RegisterRequestMonitor(base::BindRepeating(
        &BraveServiceKeyNetworkDelegateBrowserTest::HandleRequest,
        base::Unretained(this)));

    ASSERT_TRUE(https_server_.Start());
  }

  void HandleRequest(const net::test_server::HttpRequest& request) {
    base::AutoLock auto_lock(header_result_lock_);

    header_result_ = request.headers.contains("BraveServiceKey");
    const std::string* auth =
        base::FindOrNull(request.headers, "BraveServiceSignature");
    authorization_header_ = auth ? *auth : std::string();
  }

  void SetUpCommandLine(base::CommandLine* command_line) override {
    InProcessBrowserTest::SetUpCommandLine(command_line);
    mock_cert_verifier_.SetUpCommandLine(command_line);
  }

  void SetUpInProcessBrowserTestFixture() override {
    InProcessBrowserTest::SetUpInProcessBrowserTestFixture();
    mock_cert_verifier_.SetUpInProcessBrowserTestFixture();
  }

  void TearDownInProcessBrowserTestFixture() override {
    mock_cert_verifier_.TearDownInProcessBrowserTestFixture();
    InProcessBrowserTest::TearDownInProcessBrowserTestFixture();
  }

  const net::EmbeddedTestServer& https_server() { return https_server_; }

  bool header_result() {
    base::AutoLock auto_lock(header_result_lock_);
    return header_result_;
  }

  std::string authorization_header() {
    base::AutoLock auto_lock(header_result_lock_);
    return authorization_header_;
  }

 private:
  content::ContentMockCertVerifier mock_cert_verifier_;
  net::test_server::EmbeddedTestServer https_server_;
  mutable base::Lock header_result_lock_;
  bool header_result_ = false;
  std::string authorization_header_;
};

IN_PROC_BROWSER_TEST_F(BraveServiceKeyNetworkDelegateBrowserTest,
                       NotIncludesBraveServiceKey) {
  GURL target = https_server().GetURL("notbrave.com", "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_FALSE(header_result());

  target = https_server().GetURL("brave.com", "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_FALSE(header_result());

  target = https_server().GetURL("bravesoftware.com", "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_FALSE(header_result());

  target = https_server().GetURL("brave.demo.com", "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_FALSE(header_result());

  target = https_server().GetURL("demo.brave.com", "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_FALSE(header_result());

  target = https_server().GetURL("randomdomain.com", "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_FALSE(header_result());
}

// Growser-245, Growser-352: the header goes out only when there is a key to
// send. Ours is empty, so none of these hosts - our own updater host included,
// which is also our translate backend - may receive it.
IN_PROC_BROWSER_TEST_F(BraveServiceKeyNetworkDelegateBrowserTest,
                       IncludesBraveServiceKey) {
  const bool has_services_key =
      !std::string_view(BUILDFLAG(BRAVE_SERVICES_KEY)).empty();
  GURL target = https_server().GetURL(kExtensionUpdaterDomain, "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_EQ(has_services_key, header_result());

  target = https_server().GetURL(
      GURL(BUILDFLAG(UPDATER_PROD_ENDPOINT)).host(), "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_EQ(has_services_key, header_result());

  target = https_server().GetURL("search.brave.com", "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_EQ(has_services_key, header_result());

  target = https_server().GetURL("search.brave.software", "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_EQ(has_services_key, header_result());
}

// Growser-444: the search signature is an HMAC under SERVICE_KEY_SEARCH, so
// it goes out only when there is a key to sign with. Ours is empty.
IN_PROC_BROWSER_TEST_F(BraveServiceKeyNetworkDelegateBrowserTest,
                       IncludesAuthorizationHeaderForSearchDomains) {
  const bool has_search_key =
      !std::string_view(BUILDFLAG(SERVICE_KEY_SEARCH)).empty();
  for (const char* host : {"search.brave.com", "search.brave.software"}) {
    GURL target = https_server().GetURL(host, "/index.html");
    ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
    if (has_search_key) {
      EXPECT_THAT(authorization_header(),
                  ::testing::StartsWith("Signature keyId="))
          << host;
      EXPECT_THAT(authorization_header(),
                  ::testing::HasSubstr("headers=\"(request-target)\""))
          << host;
    } else {
      EXPECT_EQ("", authorization_header()) << host;
    }
  }

  GURL target = https_server().GetURL(kExtensionUpdaterDomain, "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_TRUE(authorization_header().empty());

  target = https_server().GetURL("brave.com", "/index.html");
  ASSERT_TRUE(ui_test_utils::NavigateToURL(browser(), target));
  EXPECT_TRUE(authorization_header().empty());
}
