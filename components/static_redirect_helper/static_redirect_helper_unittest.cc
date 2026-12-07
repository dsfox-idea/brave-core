// Copyright (c) 2025 The Brave Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include <string>
#include <string_view>

#include "brave/components/safebrowsing/buildflags.h"
#include "brave/components/static_redirect_helper/static_redirect_helper.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace brave {

// Growser-45: the favicon and autofill redirects go to OUR backend, not to
// Brave's proxy. Chromium's UI asks Google's faviconV2 service for the icons
// of sites in history, bookmarks and new-tab tiles, so whoever answers it
// learns which sites a person keeps; sending that to Brave instead of Google
// only moves the knowledge. The expectations below are built from the same
// buildflag the code redirects to, so moving the endpoint moves the test
// with it rather than reddening it.
class StaticRedirectHelperUnitTest : public testing::Test {
 public:
  StaticRedirectHelperUnitTest() = default;
  ~StaticRedirectHelperUnitTest() override = default;
};

TEST_F(StaticRedirectHelperUnitTest, FaviconServiceMatch) {
  GURL old_url = GURL(
      "https://t0.gstatic.com/"
      "faviconV2?client=chrome&nfrp=2&check_seen=true&size=32&min_size=16&max_"
      "size=256&fallback_opts=TYPE,SIZE,URL&url=https://search.brave.com/");
  GURL new_url;

  brave::StaticRedirectHelper(old_url, &new_url);

  EXPECT_EQ(
      new_url.spec(),
      std::string("https://") + BUILDFLAG(BRAVE_REDIRECTOR_ENDPOINT)
          + "/faviconV2?client=chrome&nfrp=2&check_seen=true&size=32&min_size"
            "=16&max_size=256&fallback_opts=TYPE,SIZE,URL"
            "&url=https://search.brave.com/");
}

// Growser-gh61: the icon of a site is asked of our proxy by origin only, and a
// page that is not http(s) gets no request at all.
TEST_F(StaticRedirectHelperUnitTest, ProxiedFaviconURL) {
  const GURL url =
      brave::GetProxiedFaviconURL(GURL("https://mail.google.com/u/0?x=1"));
  std::string_view redirector = BUILDFLAG(BRAVE_REDIRECTOR_ENDPOINT);
  if (redirector.empty()) {
    EXPECT_FALSE(url.is_valid());
    return;
  }
  EXPECT_EQ(url.host(), redirector);
  EXPECT_EQ(url.path(), "/faviconV2");
  EXPECT_NE(url.query().find("url=https%3A%2F%2Fmail.google.com%2F"),
            std::string::npos);
  EXPECT_EQ(url.query().find("u%2F0"), std::string::npos);

  EXPECT_NE(brave::GetProxiedFaviconURL(GURL("https://www.google.com/"))
                .query()
                .find("url=https%3A%2F%2Fgoogle.com%2F"),
            std::string::npos);
  EXPECT_FALSE(brave::GetProxiedFaviconURL(GURL("chrome://settings")).is_valid());
}

TEST_F(StaticRedirectHelperUnitTest, FaviconServiceMatchNoParams) {
  GURL old_url = GURL("https://t0.gstatic.com/faviconV2");
  GURL new_url;

  brave::StaticRedirectHelper(old_url, &new_url);

  EXPECT_EQ(new_url.spec(), std::string("https://")
                                + BUILDFLAG(BRAVE_REDIRECTOR_ENDPOINT)
                                + "/faviconV2");
}

TEST_F(StaticRedirectHelperUnitTest, DontMatchGstaticImages) {
  GURL old_url = GURL(
      "https://t0.gstatic.com/"
      "images?client=chrome&nfrp=2&check_seen=true&size=32&min_size=16&max_"
      "size=256&fallback_opts=TYPE,SIZE,URL&url=https://search.brave.com/");
  GURL new_url;

  brave::StaticRedirectHelper(old_url, &new_url);

  EXPECT_EQ(new_url.spec(), "");
}

TEST_F(StaticRedirectHelperUnitTest, FaviconServicePartialMatch) {
  GURL old_url = GURL("https://t0.gstatic.com/faviconV");
  GURL new_url;

  brave::StaticRedirectHelper(old_url, &new_url);

  EXPECT_EQ(new_url.spec(), "");
}

TEST_F(StaticRedirectHelperUnitTest, FaviconServiceCloseButNoMatch) {
  GURL old_url = GURL("https://t0.gstatic.com/faviconV1");
  GURL new_url;

  brave::StaticRedirectHelper(old_url, &new_url);

  EXPECT_EQ(new_url.spec(), "");
}

}  // namespace brave
