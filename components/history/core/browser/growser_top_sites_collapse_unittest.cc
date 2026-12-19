// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/components/history/core/browser/growser_top_sites_collapse.h"

#include <algorithm>
#include <set>
#include <string>

#include "base/files/scoped_temp_dir.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/test/task_environment.h"
#include "base/time/time.h"
#include "brave/components/growser_top_sites/site_key.h"
#include "components/history/core/browser/history_constants.h"
#include "components/history/core/browser/history_database_params.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_types.h"
#include "components/history/core/browser/top_sites_impl.h"
#include "components/history/core/test/history_service_test_util.h"
#include "components/history/core/test/test_history_database.h"
#include "components/history/core/test/wait_top_sites_loaded_observer.h"
#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"

namespace history {

namespace {

MostVisitedURL Page(std::string_view url,
                    double score,
                    int visit_count = 1,
                    std::u16string title = u"Article") {
  MostVisitedURL page(GURL(url), title);
  page.score = score;
  page.visit_count = visit_count;
  return page;
}

bool NothingBlocked(const GURL&) {
  return false;
}

}  // namespace

TEST(GrowserTopSitesCollapseTest, PagesOfOneSiteBecomeOneEntryAtItsRoot) {
  MostVisitedURLList urls = {
      Page("https://lenta.ru/news/1/", 5, 2),
      Page("https://example.com/", 4, 1, u"Example Domain"),
      Page("https://lenta.ru/news/2/", 3, 3),
      Page("https://www.lenta.ru/news/3/", 2, 4),
  };
  urls[2].last_visit_time = base::Time::FromSecondsSinceUnixEpoch(100);

  CollapseBySite(urls, &NothingBlocked);

  ASSERT_EQ(2u, urls.size());
  EXPECT_EQ(GURL("https://lenta.ru/"), urls[0].url);
  EXPECT_EQ(u"lenta.ru", urls[0].title);
  EXPECT_DOUBLE_EQ(10.0, urls[0].score);
  EXPECT_EQ(9, urls[0].visit_count);
  EXPECT_EQ(base::Time::FromSecondsSinceUnixEpoch(100),
            urls[0].last_visit_time);
  EXPECT_EQ(GURL("https://example.com/"), urls[1].url);
  EXPECT_EQ(u"Example Domain", urls[1].title);
}

TEST(GrowserTopSitesCollapseTest, ASiteRanksByItsPagesTogether) {
  MostVisitedURLList urls = {
      Page("https://example.com/", 5),
      Page("https://lenta.ru/news/1/", 3),
      Page("https://lenta.ru/news/2/", 3),
  };

  CollapseBySite(urls, &NothingBlocked);

  ASSERT_EQ(2u, urls.size());
  EXPECT_EQ(GURL("https://lenta.ru/"), urls[0].url);
  EXPECT_EQ(GURL("https://example.com/"), urls[1].url);
}

TEST(GrowserTopSitesCollapseTest, TheRootPageNamesItsSite) {
  MostVisitedURLList urls = {
      Page("https://www.lenta.ru/news/1/", 5),
      Page("https://www.lenta.ru/", 1, 1, u"Lenta.ru"),
  };

  CollapseBySite(urls, &NothingBlocked);

  ASSERT_EQ(1u, urls.size());
  EXPECT_EQ(GURL("https://www.lenta.ru/"), urls[0].url);
  EXPECT_EQ(u"Lenta.ru", urls[0].title);
}

TEST(GrowserTopSitesCollapseTest, ABlockedRootDropsTheWholeSite) {
  MostVisitedURLList urls = {
      Page("https://lenta.ru/news/1/", 5),
      Page("https://lenta.ru/news/2/", 4),
      Page("https://example.com/a", 3),
  };

  CollapseBySite(
      urls, [](const GURL& url) { return url == GURL("https://lenta.ru/"); });

  ASSERT_EQ(1u, urls.size());
  EXPECT_EQ(GURL("https://example.com/"), urls[0].url);
}

TEST(GrowserTopSitesCollapseTest, PagesThatAreNotOfASiteStayAsTheyAre) {
  const std::string extension =
      "chrome-extension://abcdefghijklmnopabcdefghijklmnop/";
  MostVisitedURLList urls = {
      Page("file:///C:/notes.html", 4),
      Page("file:///C:/todo.html", 3),
      Page((extension + "tabs.html").c_str(), 2),
      Page((extension + "options.html").c_str(), 1),
  };

  CollapseBySite(urls, &NothingBlocked);

  ASSERT_EQ(4u, urls.size());
  EXPECT_EQ(GURL("file:///C:/notes.html"), urls[0].url);
  EXPECT_EQ(GURL(extension + "tabs.html"), urls[2].url);
}

TEST(GrowserTopSitesCollapseTest, AnInternationalHostIsNamedInItsOwnLetters) {
  MostVisitedURLList urls = {
      Page("https://xn--80aswg.xn--p1ai/news/1", 1),
  };

  CollapseBySite(urls, &NothingBlocked);

  ASSERT_EQ(1u, urls.size());
  EXPECT_EQ(u"\u0441\u0430\u0439\u0442.\u0440\u0444", urls[0].title);
}

// The collapse as Most Visited runs it: history holds pages, the list holds
// sites (growser#462).
class GrowserTopSitesTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(temp_dir_.CreateUniqueTempDir());
    TopSitesImpl::RegisterPrefs(prefs_.registry());
    history_service_ = std::make_unique<HistoryService>();
    history_service_->Init(
        TestHistoryDatabaseParamsForPath(temp_dir_.GetPath()));
    top_sites_ = base::MakeRefCounted<TopSitesImpl>(
        &prefs_, history_service_.get(), /*template_url_service=*/nullptr,
        PrepopulatedPageList(),
        base::BindRepeating([](const GURL& url) { return url.is_valid(); }));
    top_sites_->Init(temp_dir_.GetPath().Append(kTopSitesFilename));
    WaitTopSitesLoadedObserver(top_sites_).Run();
  }

  void TearDown() override {
    top_sites_->ShutdownOnUIThread();
    top_sites_ = nullptr;
    task_environment_.RunUntilIdle();
    history_service_->Shutdown();
  }

  // Each page gets its own title: history already folds pages that share a
  // host and a title, and articles do not.
  void Visit(const GURL& url, int times) {
    for (int visit = 0; visit < times; ++visit) {
      history_service_->AddPage(url, base::Time::Now(), 1, 0, GURL(), {url},
                                ui::PAGE_TRANSITION_TYPED, SOURCE_BROWSED,
                                VisitResponseCodeCategory::kNot404, false);
    }
    history_service_->SetPageTitle(url, base::UTF8ToUTF16(url.path()));
  }

  MostVisitedURLList QueryTopSites() {
    top_sites_->SyncWithHistory();
    BlockUntilHistoryProcessesPendingRequests(history_service_.get());
    task_environment_.RunUntilIdle();
    MostVisitedURLList result;
    top_sites_->GetMostVisitedURLs(
        base::BindOnce([](MostVisitedURLList* out,
                          const MostVisitedURLList& urls) { *out = urls; },
                       &result));
    return result;
  }

  // Twenty articles of one site, read twice each, and one page each of
  // twelve other sites: more pages than the list holds sites.
  void ReadTheNews() {
    for (int article = 0; article < 20; ++article) {
      Visit(GURL("https://lenta.ru/news/" + base::NumberToString(article)), 2);
    }
    for (int site = 0; site < 12; ++site) {
      Visit(GURL("https://site" + base::NumberToString(site) + ".example/"), 1);
    }
  }

  static std::string Describe(const MostVisitedURLList& urls) {
    std::string text;
    for (const auto& url : urls) {
      text += url.url.spec() +
              " visits=" + base::NumberToString(url.visit_count) +
              " score=" + base::NumberToString(url.score) + "\n";
    }
    return text;
  }

  static std::set<std::string> Sites(const MostVisitedURLList& urls) {
    std::set<std::string> sites;
    for (const auto& url : urls) {
      sites.insert(growser_top_sites::SiteKey(url.url));
    }
    return sites;
  }

  base::test::TaskEnvironment task_environment_;
  base::ScopedTempDir temp_dir_;
  TestingPrefServiceSimple prefs_;
  std::unique_ptr<HistoryService> history_service_;
  scoped_refptr<TopSitesImpl> top_sites_;
};

TEST_F(GrowserTopSitesTest, TheListHoldsSitesNotPages) {
  ReadTheNews();

  const MostVisitedURLList urls = QueryTopSites();

  ASSERT_EQ(12u, urls.size()) << Describe(urls);
  EXPECT_EQ(12u, Sites(urls).size()) << Describe(urls);
  EXPECT_EQ(GURL("https://lenta.ru/"), urls[0].url) << Describe(urls);
  EXPECT_EQ(40, urls[0].visit_count) << Describe(urls);
}

TEST_F(GrowserTopSitesTest, RemovingASiteRemovesItsLaterPagesToo) {
  ReadTheNews();
  ASSERT_EQ(GURL("https://lenta.ru/"), QueryTopSites().at(0).url);

  top_sites_->AddBlockedUrl(GURL("https://lenta.ru/"));
  Visit(GURL("https://lenta.ru/news/new"), 3);
  const MostVisitedURLList urls = QueryTopSites();

  EXPECT_EQ(12u, urls.size());
  EXPECT_EQ(0u, Sites(urls).count("lenta.ru"));
}

TEST_F(GrowserTopSitesTest, ARemovedSiteDoesNotComeBackAtAnotherRoot) {
  Visit(GURL("https://lenta.ru/news/1"), 2);
  ASSERT_EQ(1u, Sites(QueryTopSites()).count("lenta.ru"));
  top_sites_->AddBlockedUrl(GURL("https://lenta.ru/"));

  for (const char* page : {"https://www.lenta.ru/news/2",
                           "http://lenta.ru/news/3", "https://m.lenta.ru/"}) {
    Visit(GURL(page), 9);
    const MostVisitedURLList urls = QueryTopSites();
    EXPECT_EQ(0u, Sites(urls).count("lenta.ru")) << page << "\n"
                                                 << Describe(urls);
  }

  // Undo names the root the tile had; the site returns at its best page.
  top_sites_->RemoveBlockedUrl(GURL("https://lenta.ru/"));
  EXPECT_EQ(1u, Sites(QueryTopSites()).count("lenta.ru"));
}

TEST_F(GrowserTopSitesTest, RemovingASiteWithManyPagesLeavesAFullList) {
  for (int article = 0; article < 70; ++article) {
    Visit(GURL("https://lenta.ru/news/" + base::NumberToString(article)), 2);
  }
  for (int site = 0; site < 12; ++site) {
    Visit(GURL("https://site" + base::NumberToString(site) + ".example/"), 1);
  }

  top_sites_->AddBlockedUrl(GURL("https://lenta.ru/"));

  const MostVisitedURLList urls = QueryTopSites();
  EXPECT_EQ(12u, Sites(urls).size()) << Describe(urls);
}

TEST_F(GrowserTopSitesTest, APageRemovedBeforeSitesWereListedStaysRemoved) {
  Visit(GURL("https://example.com/a"), 2);
  Visit(GURL("https://example.com/b"), 1);

  top_sites_->AddBlockedUrl(GURL("https://example.com/a"));
  const MostVisitedURLList urls = QueryTopSites();

  ASSERT_EQ(1u, Sites(urls).count("example.com")) << Describe(urls);
  const auto site = std::ranges::find(urls, GURL("https://example.com/"),
                                      &MostVisitedURL::url);
  ASSERT_NE(site, urls.end());
  EXPECT_EQ(1, site->visit_count);
}

}  // namespace history
