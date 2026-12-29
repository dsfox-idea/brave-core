/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#501: with the setting on, the OS confirms the user before an
// extension gets permissions - through the install prompt, and through the
// app-menu bubble that re-enables an extension whose permissions grew.

#include <memory>
#include <string>

#include "base/files/file_path.h"
#include "base/files/scoped_temp_dir.h"
#include "base/run_loop.h"
#include "base/test/bind.h"
#include "base/test/run_until.h"
#include "brave/browser/extensions/growser_install_auth.h"
#include "brave/common/pref_names.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/extensions/extension_browsertest.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/global_error/global_error.h"
#include "chrome/browser/ui/global_error/global_error_service.h"
#include "chrome/browser/ui/global_error/global_error_service_factory.h"
#include "components/device_reauth/mock_device_authenticator.h"
#include "components/prefs/pref_service.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/test_utils.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/test/test_extension_dir.h"
#include "testing/gmock/include/gmock/gmock.h"

namespace {

using testing::_;

class GrowserInstallAuthBrowserTest : public extensions::ExtensionBrowserTest {
 protected:
  void SetUpOnMainThread() override {
    extensions::ExtensionBrowserTest::SetUpOnMainThread();
    g_browser_process->local_state()->SetBoolean(
        kGrowserConfirmExtensionInstalls, true);
    growser::SetAuthenticatorFactoryForTesting(
        base::BindLambdaForTesting([this]() {
          ++asked_;
          auto authenticator =
              std::make_unique<device_reauth::MockDeviceAuthenticator>();
          ON_CALL(*authenticator, CanAuthenticateWithBiometricOrScreenLock())
              .WillByDefault(testing::Return(true));
          EXPECT_CALL(*authenticator, AuthenticateWithMessage(_, _))
              .WillOnce([this](const std::u16string&,
                               base::OnceCallback<void(bool)> callback) {
                std::move(callback).Run(authenticated_);
              });
          return std::unique_ptr<device_reauth::DeviceAuthenticator>(
              std::move(authenticator));
        }));
  }

  void TearDownOnMainThread() override {
    content::RunAllTasksUntilIdle();
    growser::SetAuthenticatorFactoryForTesting({});
    extensions::ExtensionBrowserTest::TearDownOnMainThread();
  }

  // An extension whose prompt warns: it reads the browsing history.
  base::FilePath PackWarningExtension() {
    dir_.WriteManifest(R"({
      "name": "Grabber",
      "version": "1",
      "manifest_version": 3,
      "permissions": ["tabs"]
    })");
    return dir_.Pack();
  }

  bool authenticated_ = true;
  int asked_ = 0;
  extensions::TestExtensionDir dir_;
};

IN_PROC_BROWSER_TEST_F(GrowserInstallAuthBrowserTest,
                       InstallWaitsForTheOsAnswer) {
  authenticated_ = false;
  EXPECT_FALSE(InstallExtensionWithUIAutoConfirm(PackWarningExtension(),
                                                 /*expected_change=*/0));
  EXPECT_EQ(asked_, 1);

  authenticated_ = true;
  EXPECT_TRUE(InstallExtensionWithUIAutoConfirm(PackWarningExtension(),
                                                /*expected_change=*/1));
  EXPECT_EQ(asked_, 2);
}

IN_PROC_BROWSER_TEST_F(GrowserInstallAuthBrowserTest,
                       SettingOffInstallsWithoutAsking) {
  g_browser_process->local_state()->SetBoolean(
      kGrowserConfirmExtensionInstalls, false);
  authenticated_ = false;
  EXPECT_TRUE(InstallExtensionWithUIAutoConfirm(PackWarningExtension(),
                                                /*expected_change=*/1));
  EXPECT_EQ(asked_, 0);
}

// Chromium's own fixture data: v1, then v2 that adds "tabs", which disables
// the extension and puts the re-enable bubble in the app menu.
IN_PROC_BROWSER_TEST_F(GrowserInstallAuthBrowserTest,
                       BubbleReEnablesOnlyOnceConfirmed) {
  base::ScopedTempDir temp;
  ASSERT_TRUE(temp.CreateUniqueTempDir());
  const base::FilePath data = test_data_dir_.AppendASCII("permissions_increase");
  const base::FilePath v1 = PackExtensionWithOptions(
      data.AppendASCII("v1"), temp.GetPath().AppendASCII("v1.crx"),
      data.AppendASCII("permissions.pem"), base::FilePath());
  const extensions::Extension* extension = InstallExtension(v1, 1);
  ASSERT_TRUE(extension);
  const std::string id = extension->id();
  // The update is not a prompt, so nothing asks yet.
  UpdateExtension(id, data.AppendASCII("v2.crx"), -1);
  content::RunAllTasksUntilIdle();
  ASSERT_TRUE(extension_registry()->disabled_extensions().Contains(id));
  EXPECT_EQ(asked_, 0);

  GlobalErrorWithStandardBubble* bubble = nullptr;
  for (GlobalError* error :
       GlobalErrorServiceFactory::GetForProfile(profile())->errors()) {
    // The range ExtensionDisabledGlobalError takes its ids from.
    if (error->MenuItemCommandID() >= IDC_EXTENSION_INSTALL_ERROR_FIRST &&
        error->MenuItemCommandID() < IDC_EXTENSION_INSTALL_ERROR_FIRST + 101) {
      bubble = static_cast<GlobalErrorWithStandardBubble*>(error);
    }
  }
  ASSERT_TRUE(bubble);

  authenticated_ = false;
  bubble->BubbleViewAcceptButtonPressed(browser());
  ASSERT_TRUE(base::test::RunUntil([&] { return asked_ == 1; }));
  content::RunAllTasksUntilIdle();
  EXPECT_TRUE(extension_registry()->disabled_extensions().Contains(id));

  authenticated_ = true;
  bubble->BubbleViewAcceptButtonPressed(browser());
  ASSERT_TRUE(base::test::RunUntil([&] {
    return extension_registry()->enabled_extensions().Contains(id);
  }));
  EXPECT_EQ(asked_, 2);
}

}  // namespace
