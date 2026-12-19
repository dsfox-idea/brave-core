// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/growser_top_sites/site_key.h"

#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace growser_top_sites {

TEST(GrowserSiteKeyTest, PagesOfOneDomainAreOneSite) {
  EXPECT_EQ("lenta.ru", SiteKey(GURL("https://lenta.ru/news/2026/12/14/a/")));
  EXPECT_EQ("lenta.ru", SiteKey(GURL("https://www.lenta.ru/b")));
  EXPECT_EQ("lenta.ru", SiteKey(GURL("https://m.lenta.ru/")));
  EXPECT_EQ("wikipedia.org", SiteKey(GURL("https://en.wikipedia.org/wiki/A")));
  EXPECT_EQ("wikipedia.org", SiteKey(GURL("https://ru.wikipedia.org/wiki/B")));
}

TEST(GrowserSiteKeyTest, ListedServicesAreSitesOfTheirOwn) {
  EXPECT_EQ("mail.google.com",
            SiteKey(GURL("https://mail.google.com/mail/u/0")));
  EXPECT_EQ("music.yandex.ru", SiteKey(GURL("https://music.yandex.ru/home")));
  EXPECT_EQ("google.com", SiteKey(GURL("https://www.google.com/")));
  EXPECT_EQ("yandex.ru", SiteKey(GURL("https://yandex.ru/pogoda")));
}

TEST(GrowserSiteKeyTest, HostsWithoutARegistrableDomainStandAlone) {
  // A private registry counts: two GitHub Pages sites are two sites.
  EXPECT_EQ("alice.github.io", SiteKey(GURL("https://alice.github.io/x")));
  EXPECT_EQ("192.168.1.1", SiteKey(GURL("http://192.168.1.1/admin")));
  EXPECT_EQ("localhost", SiteKey(GURL("http://localhost/")));
}

TEST(GrowserSiteKeyTest, EveryPortOfALocalAddressIsASite) {
  EXPECT_EQ("192.168.1.1:5000", SiteKey(GURL("http://192.168.1.1:5000/nas")));
  EXPECT_EQ("[::1]:8080", SiteKey(GURL("http://[::1]:8080/")));
  EXPECT_EQ("localhost:3000", SiteKey(GURL("http://localhost:3000/")));
  EXPECT_EQ("lenta.ru", SiteKey(GURL("https://lenta.ru:8443/")));
}

TEST(GrowserSiteKeyTest, OnlyWebPagesBelongToASite) {
  EXPECT_EQ("", SiteKey(GURL("file:///C:/notes.html")));
  EXPECT_EQ("", SiteKey(GURL("chrome-extension://"
                             "abcdefghijklmnopabcdefghijklmnop/tabs.html")));
}

}  // namespace growser_top_sites
