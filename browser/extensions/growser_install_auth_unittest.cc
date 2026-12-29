/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/extensions/growser_install_auth.h"

#include <memory>
#include <optional>
#include <utility>

#include "base/test/bind.h"
#include "brave/common/pref_names.h"
#include "chrome/test/base/testing_browser_process.h"
#include "chrome/test/base/testing_profile.h"
#include "components/device_reauth/mock_device_authenticator.h"
#include "components/prefs/testing_pref_service.h"
#include "content/public/test/browser_task_environment.h"
#include "extensions/browser/install_prompt_data.h"
#include "extensions/common/extension_builder.h"
#include "extensions/common/permissions/permission_message.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace growser {

namespace {

using Client = extensions::ExtensionInstallPromptClient;
using Prompt = extensions::InstallPromptData;
using testing::_;

class GrowserInstallAuthTest : public testing::Test {
 protected:
  void SetUp() override {
    SetAuthenticatorFactoryForTesting(base::BindLambdaForTesting([this]() {
      ++authenticators_;
      auto authenticator =
          std::make_unique<device_reauth::MockDeviceAuthenticator>();
      ON_CALL(*authenticator, CanAuthenticateWithBiometricOrScreenLock())
          .WillByDefault(testing::Return(os_can_check_));
      if (!os_can_check_) {
        EXPECT_CALL(*authenticator, AuthenticateWithMessage(_, _)).Times(0);
      } else {
        EXPECT_CALL(*authenticator, AuthenticateWithMessage(_, _))
            .WillOnce([this](const std::u16string& message,
                             base::OnceCallback<void(bool)> callback) {
              last_message_ = message;
              std::move(callback).Run(authenticated_);
            });
      }
      return std::unique_ptr<device_reauth::DeviceAuthenticator>(
          std::move(authenticator));
    }));
  }

  void TearDown() override {
    // The authenticators are deleted by a posted task.
    task_environment_.RunUntilIdle();
    SetAuthenticatorFactoryForTesting({});
    SetSetting(false);
  }

  void SetSetting(bool on) {
    TestingBrowserProcess::GetGlobal()->GetTestingLocalState()->SetBoolean(
        kGrowserConfirmExtensionInstalls, on);
  }

  // A prompt of `type` for an extension; `warnings` permission lines.
  std::unique_ptr<Prompt> MakePrompt(Prompt::PromptType type, int warnings) {
    auto prompt = std::make_unique<Prompt>(type);
    prompt->set_extension(extension_.get());
    extensions::PermissionMessages messages;
    for (int i = 0; i < warnings; ++i) {
      messages.emplace_back(u"Read and change your data on all websites",
                            extensions::PermissionIDSet());
    }
    prompt->AddPermissionMessages(messages);
    return prompt;
  }

  // What the caller hears when the user answers `answer` to `prompt`.
  Client::Result Answer(const Prompt& prompt, Client::Result answer) {
    std::optional<Client::Result> heard;
    Client::DoneCallback done = WrapWithDeviceAuth(
        &profile_, prompt,
        base::BindLambdaForTesting([&](Client::DoneCallbackPayload payload) {
          heard = payload.result;
        }));
    std::move(done).Run(Client::DoneCallbackPayload(answer));
    EXPECT_TRUE(heard.has_value());
    return heard.value_or(Client::Result::ABORTED);
  }

  content::BrowserTaskEnvironment task_environment_;
  TestingProfile profile_;
  scoped_refptr<const extensions::Extension> extension_ =
      extensions::ExtensionBuilder("Grabber").Build();
  bool authenticated_ = true;
  bool os_can_check_ = true;
  int authenticators_ = 0;
  std::u16string last_message_;
};

}  // namespace

TEST_F(GrowserInstallAuthTest, SettingOffNeverAsks) {
  auto prompt = MakePrompt(Prompt::INSTALL_PROMPT, 2);
  EXPECT_EQ(Answer(*prompt, Client::Result::ACCEPTED),
            Client::Result::ACCEPTED);
  EXPECT_EQ(authenticators_, 0);
}

TEST_F(GrowserInstallAuthTest, NoPermissionWarningsNeverAsks) {
  SetSetting(true);
  auto prompt = MakePrompt(Prompt::INSTALL_PROMPT, 0);
  EXPECT_EQ(Answer(*prompt, Client::Result::ACCEPTED),
            Client::Result::ACCEPTED);
  EXPECT_EQ(authenticators_, 0);
}

TEST_F(GrowserInstallAuthTest, ConfirmedInstallGoesAhead) {
  SetSetting(true);
  auto prompt = MakePrompt(Prompt::INSTALL_PROMPT, 1);
  EXPECT_EQ(Answer(*prompt, Client::Result::ACCEPTED),
            Client::Result::ACCEPTED);
  EXPECT_EQ(authenticators_, 1);
  EXPECT_NE(last_message_.find(u"Grabber"), std::u16string::npos)
      << last_message_;
}

TEST_F(GrowserInstallAuthTest, WithheldHostsAreAskedAndKept) {
  SetSetting(true);
  auto prompt = MakePrompt(Prompt::INSTALL_PROMPT, 1);
  EXPECT_EQ(
      Answer(*prompt, Client::Result::ACCEPTED_WITH_WITHHELD_PERMISSIONS),
      Client::Result::ACCEPTED_WITH_WITHHELD_PERMISSIONS);
  EXPECT_EQ(authenticators_, 1);
}

// Every prompt that gives permissions is gated, not only an install.
TEST_F(GrowserInstallAuthTest, UnconfirmedAcceptIsCancelled) {
  SetSetting(true);
  authenticated_ = false;
  for (Prompt::PromptType type :
       {Prompt::INSTALL_PROMPT, Prompt::RE_ENABLE_PROMPT,
        Prompt::PERMISSIONS_PROMPT, Prompt::EXTERNAL_INSTALL_PROMPT,
        Prompt::REMOTE_INSTALL_PROMPT, Prompt::REPAIR_PROMPT}) {
    auto prompt = MakePrompt(type, 1);
    EXPECT_EQ(Answer(*prompt, Client::Result::ACCEPTED),
              Client::Result::USER_CANCELED)
        << type;
  }
  EXPECT_EQ(authenticators_, 6);
}

TEST_F(GrowserInstallAuthTest, CancelNeverAsks) {
  SetSetting(true);
  auto prompt = MakePrompt(Prompt::INSTALL_PROMPT, 1);
  EXPECT_EQ(Answer(*prompt, Client::Result::USER_CANCELED),
            Client::Result::USER_CANCELED);
  EXPECT_EQ(Answer(*prompt, Client::Result::ABORTED),
            Client::Result::ABORTED);
  EXPECT_EQ(authenticators_, 0);
}

// Windows answers yes at once for an account with no password, Hello or PIN,
// so an OS that cannot check the user is a no, and nothing is shown.
TEST_F(GrowserInstallAuthTest, OsThatCannotCheckIsANo) {
  SetSetting(true);
  os_can_check_ = false;
  auto prompt = MakePrompt(Prompt::INSTALL_PROMPT, 1);
  EXPECT_EQ(Answer(*prompt, Client::Result::ACCEPTED),
            Client::Result::USER_CANCELED);

  int enabled = 0;
  AfterDeviceAuth(&profile_, u"Grabber",
                  base::BindLambdaForTesting([&] { ++enabled; }))
      .Run();
  EXPECT_EQ(enabled, 0);
  EXPECT_EQ(authenticators_, 2);
}

// The setting counts when the user answers, so switching it in another
// window covers a dialog already on screen, both ways.
TEST_F(GrowserInstallAuthTest, SettingIsReadWhenTheUserAnswers) {
  auto prompt = MakePrompt(Prompt::INSTALL_PROMPT, 1);
  authenticated_ = false;
  std::optional<Client::Result> heard;
  auto listen = [&] {
    return base::BindLambdaForTesting(
        [&](Client::DoneCallbackPayload payload) { heard = payload.result; });
  };

  Client::DoneCallback opened_off = WrapWithDeviceAuth(&profile_, *prompt,
                                                       listen());
  SetSetting(true);
  std::move(opened_off).Run(Client::DoneCallbackPayload(
      Client::Result::ACCEPTED));
  EXPECT_EQ(heard, Client::Result::USER_CANCELED);
  EXPECT_EQ(authenticators_, 1);

  Client::DoneCallback opened_on = WrapWithDeviceAuth(&profile_, *prompt,
                                                      listen());
  SetSetting(false);
  std::move(opened_on).Run(Client::DoneCallbackPayload(
      Client::Result::ACCEPTED));
  EXPECT_EQ(heard, Client::Result::ACCEPTED);
  EXPECT_EQ(authenticators_, 1);
}

// Turned on, the switch stays in settings even where the OS can no longer
// check the user, or nobody could turn it off again.
TEST_F(GrowserInstallAuthTest, SwitchThatIsOnIsAlwaysOffered) {
  SetSetting(true);
  EXPECT_TRUE(ExtensionInstallAuthAvailable());
}

// A request to a parent or an administrator grants nothing here.
TEST_F(GrowserInstallAuthTest, RequestPromptsAreNotGated) {
  SetSetting(true);
  auto prompt = MakePrompt(Prompt::EXTENSION_REQUEST_PROMPT, 1);
  EXPECT_EQ(Answer(*prompt, Client::Result::ACCEPTED),
            Client::Result::ACCEPTED);
  EXPECT_EQ(authenticators_, 0);
}

// The app-menu bubble's re-enable.
TEST_F(GrowserInstallAuthTest, BubbleEnablesOnlyOnceConfirmed) {
  int enabled = 0;
  auto enable = [&] {
    return base::BindLambdaForTesting([&] { ++enabled; });
  };

  AfterDeviceAuth(&profile_, u"Grabber", enable()).Run();
  EXPECT_EQ(enabled, 1);
  EXPECT_EQ(authenticators_, 0);

  SetSetting(true);
  AfterDeviceAuth(&profile_, u"Grabber", enable()).Run();
  EXPECT_EQ(enabled, 2);

  authenticated_ = false;
  AfterDeviceAuth(&profile_, u"Grabber", enable()).Run();
  EXPECT_EQ(enabled, 2);
  EXPECT_EQ(authenticators_, 2);
}

}  // namespace growser
