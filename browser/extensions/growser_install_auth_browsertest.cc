/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

// growser#501: with the setting on, the OS confirms the user before an
// extension gets permissions - through the install prompt, and through the
// app-menu bubble that re-enables an extension whose permissions grew.

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/files/scoped_temp_dir.h"
#include "base/run_loop.h"
#include "base/test/bind.h"
#include "base/test/run_until.h"
#include "base/values.h"
#include "brave/browser/extensions/growser_install_auth.h"
#include "brave/common/pref_names.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/extensions/extension_browsertest.h"
#include "chrome/browser/extensions/external_install_error.h"
#include "chrome/browser/extensions/external_install_manager.h"
#include "chrome/browser/extensions/external_provider_manager.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/global_error/global_error_waiter.h"
#include "chrome/browser/ui/browser.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/global_error/global_error.h"
#include "chrome/browser/ui/global_error/global_error_service.h"
#include "chrome/browser/ui/global_error/global_error_service_factory.h"
#include "components/device_reauth/mock_device_authenticator.h"
#include "components/prefs/pref_service.h"
#include "content/public/test/browser_test.h"
#include "content/public/test/test_utils.h"
#include "extensions/browser/api/management/management_api.h"
#include "extensions/browser/api_test_utils.h"
#include "extensions/browser/extension_dialog_auto_confirm.h"
#include "extensions/browser/extension_function.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/mock_external_provider.h"
#include "extensions/browser/test_extension_registry_observer.h"
#include "extensions/common/feature_switch.h"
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

  // Chromium's own way to get an external install with its alert
  // (external_install_error_browsertest.cc): a provider offers the crx, the
  // extension arrives disabled, and an alert waits for the user.
  extensions::ExternalInstallError* InstallExternalExtension() {
    {
      ::test::GlobalErrorWaiter waiter(profile());
      extensions::TestExtensionRegistryObserver observer(extension_registry());
      auto* manager = extensions::ExternalProviderManager::Get(profile());
      auto provider = std::make_unique<extensions::MockExternalProvider>(
          manager, extensions::mojom::ManifestLocation::kExternalPref);
      provider->UpdateOrAddExtension(kExternalId, "1.0.0.0",
                                     test_data_dir_.AppendASCII("good.crx"));
      manager->AddProviderForTesting(std::move(provider));
      manager->CheckForExternalUpdates();
      observer.WaitForExtensionInstalled();
      waiter.Wait();
    }
    std::vector<extensions::ExternalInstallError*> errors =
        extensions::ExternalInstallManager::Get(profile())
            ->GetErrorsForTesting();
    return errors.size() == 1 ? errors[0] : nullptr;
  }

  // chrome.management.setEnabled(kExternalId, true) from the active tab, the
  // way the extensions page's toggle calls it, with any prompt accepted.
  // Answers the function's error, empty on success.
  std::string TurnOnFromTheApi(bool user_gesture) {
    extensions::ScopedTestDialogAutoConfirm accept(
        extensions::ScopedTestDialogAutoConfirm::ACCEPT);
    std::optional<ExtensionFunction::ScopedUserGestureForTests> gesture;
    if (user_gesture) {
      gesture.emplace();
    }
    auto function =
        base::MakeRefCounted<extensions::ManagementSetEnabledFunction>();
    function->SetRenderFrameHost(browser()
                                     ->tab_strip_model()
                                     ->GetActiveWebContents()
                                     ->GetPrimaryMainFrame());
    base::ListValue args;
    args.Append(kExternalId);
    args.Append(true);
    extensions::api_test_utils::RunFunction(
        function.get(), std::move(args), profile(),
        extensions::api_test_utils::FunctionMode::kNone);
    return function->GetError();
  }

  static constexpr char kExternalId[] = "ldnnhddmnhbkjipkidpdiheffobcpfmf";

  bool authenticated_ = true;
  int asked_ = 0;
  extensions::TestExtensionDir dir_;
};

// The external-install alert's accept, from its bubble or its app-menu dialog:
// both answer OnInstallPromptDone(ACCEPTED).
IN_PROC_BROWSER_TEST_F(GrowserInstallAuthBrowserTest,
                       ExternalInstallStaysDisabledWhenRefused) {
  extensions::FeatureSwitch::ScopedOverride prompt_for_external(
      extensions::FeatureSwitch::prompt_for_external_extensions(), true);
  extensions::ExternalInstallError* error = InstallExternalExtension();
  ASSERT_TRUE(error);

  authenticated_ = false;
  error->OnInstallPromptDone(extensions::ExtensionInstallPromptClient::
                                 DoneCallbackPayload(
                                     extensions::ExtensionInstallPromptClient::
                                         Result::ACCEPTED));
  ASSERT_TRUE(base::test::RunUntil([&] { return asked_ == 1; }));
  content::RunAllTasksUntilIdle();
  EXPECT_TRUE(extension_registry()->disabled_extensions().Contains(kExternalId));
}

// The extensions page's toggle, and any extension holding "management", turn
// on an unacknowledged external install through chrome.management.setEnabled.
// It takes a user gesture and Chromium's re-enable prompt, which the OS
// confirms; a refusal is an error, not a success.
IN_PROC_BROWSER_TEST_F(GrowserInstallAuthBrowserTest,
                       ExternalInstallNeedsAGestureToTurnOn) {
  extensions::FeatureSwitch::ScopedOverride prompt_for_external(
      extensions::FeatureSwitch::prompt_for_external_extensions(), true);
  ASSERT_TRUE(InstallExternalExtension());

  EXPECT_NE(TurnOnFromTheApi(/*user_gesture=*/false), "");
  content::RunAllTasksUntilIdle();
  EXPECT_EQ(asked_, 0);
  EXPECT_TRUE(extension_registry()->disabled_extensions().Contains(kExternalId));
}

IN_PROC_BROWSER_TEST_F(GrowserInstallAuthBrowserTest,
                       ExternalInstallTurnedOnFromTheApiAsksTheOs) {
  extensions::FeatureSwitch::ScopedOverride prompt_for_external(
      extensions::FeatureSwitch::prompt_for_external_extensions(), true);
  ASSERT_TRUE(InstallExternalExtension());

  authenticated_ = false;
  EXPECT_NE(TurnOnFromTheApi(/*user_gesture=*/true), "");
  EXPECT_EQ(asked_, 1);
  EXPECT_TRUE(extension_registry()->disabled_extensions().Contains(kExternalId));

  authenticated_ = true;
  EXPECT_EQ(TurnOnFromTheApi(/*user_gesture=*/true), "");
  EXPECT_EQ(asked_, 2);
  EXPECT_TRUE(extension_registry()->enabled_extensions().Contains(kExternalId));
}

IN_PROC_BROWSER_TEST_F(GrowserInstallAuthBrowserTest,
                       ExternalInstallIsEnabledOnceConfirmed) {
  extensions::FeatureSwitch::ScopedOverride prompt_for_external(
      extensions::FeatureSwitch::prompt_for_external_extensions(), true);
  extensions::ExternalInstallError* error = InstallExternalExtension();
  ASSERT_TRUE(error);

  error->OnInstallPromptDone(extensions::ExtensionInstallPromptClient::
                                 DoneCallbackPayload(
                                     extensions::ExtensionInstallPromptClient::
                                         Result::ACCEPTED));
  ASSERT_TRUE(base::test::RunUntil([&] {
    return extension_registry()->enabled_extensions().Contains(kExternalId);
  }));
  EXPECT_EQ(asked_, 1);
}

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
