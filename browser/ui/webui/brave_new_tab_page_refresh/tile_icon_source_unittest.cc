// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/ui/webui/brave_new_tab_page_refresh/tile_icon_source.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/ref_counted_memory.h"
#include "base/strings/escape.h"
#include "base/test/test_future.h"
#include "base/time/time.h"
#include "chrome/browser/favicon/favicon_service_factory.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/test/base/testing_profile.h"
#include "components/favicon/core/favicon_service.h"
#include "components/favicon_base/favicon_types.h"
#include "components/history/core/browser/history_service.h"
#include "components/keyed_service/core/service_access_type.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/test/browser_task_environment.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "services/network/test/test_network_context.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/image/image.h"
#include "url/gurl.h"

namespace brave_new_tab_page_refresh {

// The tile icons over a real favicon database (growser#462).
class TileIconSourceTest : public testing::Test {
 protected:
  void SetUp() override {
    TestingProfile::Builder builder;
    builder.AddTestingFactory(FaviconServiceFactory::GetInstance(),
                              FaviconServiceFactory::GetDefaultFactory());
    builder.AddTestingFactory(HistoryServiceFactory::GetInstance(),
                              HistoryServiceFactory::GetDefaultFactory());
    profile_ = builder.Build();
    profile_->BlockUntilHistoryProcessesPendingRequests();
    // A small icon makes the source ask the site for a larger one. Nothing
    // answers here: the test is about what the database holds.
    mojo::PendingRemote<network::mojom::NetworkContext> no_network;
    network_context_receiver_.Bind(no_network.InitWithNewPipeAndPassReceiver());
    profile_->GetDefaultStoragePartition()->SetNetworkContextForTesting(
        std::move(no_network));
    source_ = std::make_unique<TileIconSource>(profile_.get());
  }

  void TearDown() override { source_.reset(); }

  void ReadPageWithIcon(const GURL& page) {
    HistoryServiceFactory::GetForProfile(profile_.get(),
                                         ServiceAccessType::EXPLICIT_ACCESS)
        ->AddPage(page, base::Time::Now(), history::SOURCE_BROWSED);
    SkBitmap bitmap;
    bitmap.allocN32Pixels(32, 32);
    bitmap.eraseColor(SK_ColorBLUE);
    FaviconServiceFactory::GetForProfile(profile_.get(),
                                         ServiceAccessType::EXPLICIT_ACCESS)
        ->SetFavicons({page}, page.Resolve("/favicon.ico"),
                      favicon_base::IconType::kFavicon,
                      gfx::Image::CreateFrom1xBitmap(bitmap));
    profile_->BlockUntilHistoryProcessesPendingRequests();
  }

  bool HasIcon(const std::string& page) {
    base::test::TestFuture<scoped_refptr<base::RefCountedMemory>> icon;
    source_->StartDataRequest(
        GURL("chrome://growser-tile-icon/?pageUrl=" +
             base::EscapeQueryParamValue(page, /*use_plus=*/false)),
        content::WebContents::Getter(), icon.GetCallback());
    return icon.Get() && icon.Get()->size() > 0;
  }

  content::BrowserTaskEnvironment task_environment_;
  network::TestNetworkContext network_context_;
  mojo::Receiver<network::mojom::NetworkContext> network_context_receiver_{
      &network_context_};
  std::unique_ptr<TestingProfile> profile_;
  std::unique_ptr<TileIconSource> source_;
};

TEST_F(TileIconSourceTest, ARootNeverOpenedGetsTheIconOfItsHost) {
  ReadPageWithIcon(GURL("https://news.example/a/1"));

  EXPECT_TRUE(HasIcon("https://news.example/a/1"));
  EXPECT_TRUE(HasIcon("https://news.example/"));
  EXPECT_FALSE(HasIcon("https://other.example/"));
}

}  // namespace brave_new_tab_page_refresh
