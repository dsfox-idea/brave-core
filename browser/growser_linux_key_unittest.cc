// Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

// growser#480: Growser's own key in the desktop's secret store, and the one
// time the old one, kept under Brave's names, is taken over.

#include "brave/browser/growser_linux_key.h"

#include <memory>
#include <utility>

#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/path_service.h"
#include "base/scoped_environment_variable_override.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/test/bind.h"
#include "base/test/scoped_path_override.h"
#include "base/test/task_environment.h"
#include "brave/common/pref_names.h"
#include "chrome/common/chrome_constants.h"
#include "chrome/common/chrome_paths.h"
#include "chrome/common/chrome_paths_internal.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/pref_service_factory.h"
// Upstream's typed D-Bus mocks live in its test file. Its tests come along,
// and so run against our patched provider on every build.
#include "components/os_crypt/async/browser/freedesktop_secret_key_provider_unittest.cc"  // nogncheck NOLINT

namespace os_crypt_async {

using ::testing::NiceMock;

// A secret store that keeps what it is given, as GNOME's and as KDE's. One
// key is {where it is looked up, label, secret}.
class GrowserSecretKeyTest : public testing::TestWithParam<const char*> {
 protected:
  using Provider = FreedesktopSecretKeyProvider;
  using Proxy = NiceMock<MockObjectProxyWithTypedCalls>;
  using Reply = dbus::ObjectProxy::ResponseOrErrorCallback;
  using Secret =
      std::tuple<dbus::ObjectPath, std::vector<uint8_t>, std::vector<uint8_t>,
                 std::string>;

  struct StoredKey {
    std::string place;  // the application attribute, or the KWallet folder
    std::string label;
    std::string secret;
    bool operator==(const StoredKey&) const = default;
  };

  static constexpr char kOldSecret[] = "b2xkIGtleSwgb2xkIGtleQ==";
  static constexpr char kOwnSecret[] = "b3duIGtleSwgb3duIGtleQ==";

  GrowserSecretKeyTest() {
    EXPECT_CALL(*bus_, AssertOnOriginThread()).WillRepeatedly([] {});
    EXPECT_CALL(*bus_, GetObjectProxy(_, _))
        .WillRepeatedly([this](std::string_view service,
                               const dbus::ObjectPath& path) {
          auto& proxy = proxies_[path.value()];
          if (!proxy) {
            proxy = base::MakeRefCounted<Proxy>(bus_.get(),
                                                std::string(service), path);
            ON_CALL(*proxy, CallWithoutError(_, _, _, _))
                .WillByDefault(RespondWithTrue);  // NameHasOwner
            ON_CALL(*proxy, Call(_, _, _, _))
                .WillByDefault([this](const std::string& interface,
                                      const std::string& method,
                                      const ArgsVector& args, Reply* reply) {
                  if (interface == Provider::kKWalletInterface) {
                    OnKWallet(method, args, reply);
                  } else {
                    OnSecretService(method, args, reply);
                  }
                });
            ON_CALL(*proxy, ConnectToSignal(_, _, _, _))
                .WillByDefault(
                    [this](const std::string& interface,
                           const std::string& signal,
                           dbus::ObjectProxy::SignalCallback callback,
                           dbus::ObjectProxy::OnConnectedCallback connected) {
                      std::move(connected).Run(interface, signal, true);
                      wallet_opened_ = std::move(callback);
                    });
          }
          return proxy.get();
        });
  }

  static bool IsKWallet() { return std::string_view(GetParam()) == "kwallet6"; }
  static StoredKey OldKey() {
    return {IsKWallet() ? Provider::kOldKWalletFolder : Provider::kOldAppName,
            Provider::kOldKeyName, kOldSecret};
  }
  static StoredKey OwnKey(const std::string& secret) {
    return {IsKWallet() ? Provider::kKWalletFolder : Provider::kAppName,
            Provider::kKeyName, secret};
  }

  // What GetKey() answers on a store that holds `stored_`.
  std::optional<Encryptor::Key> GetKey(bool may_use_old_key) {
    Provider provider(GetParam(), kProductName, bus_, may_use_old_key);
    std::optional<Encryptor::Key> key;
    bool answered = false;
    provider.GetKey(base::BindLambdaForTesting(
        [&](const std::string& tag,
            base::expected<Encryptor::Key, KeyProvider::KeyError> result) {
          answered = true;
          if (result.has_value()) {
            key.emplace(std::move(*result));
          }
        }));
    if (IsKWallet()) {
      auto signal = dbus::Signal(Provider::kKWalletInterface,
                                 Provider::kKWalletSignalWalletAsyncOpened);
      dbus::MessageWriter writer(&signal);
      dbus_utils::WriteValue(writer, kTransactionId);
      dbus_utils::WriteValue(writer, kKWalletHandle);
      wallet_opened_.Run(&signal);
    }
    EXPECT_TRUE(answered);
    return key;
  }

  // The key a secret gives, read through our own name.
  std::optional<Encryptor::Key> KeyOf(const std::string& secret) {
    auto stored = std::exchange(stored_, {OwnKey(secret)});
    auto key = GetKey(/*may_use_old_key=*/false);
    stored_ = std::move(stored);
    return key;
  }

  std::vector<StoredKey> stored_;
  std::vector<std::string> places_asked_;
  enum class Writes { kWork, kRefused, kUnanswered };
  Writes writes_ = Writes::kWork;

 private:
  template <typename... Args>
  static void Answer(Reply* reply, Args&&... args) {
    RespondWith(std::forward<Args>(args)...)("", "", {}, reply);
  }

  static dbus::ObjectPath PathOf(size_t index) {
    return dbus::ObjectPath(std::string(kCollectionPath) + "/" +
                            base::NumberToString(index));
  }

  void OnSecretService(const std::string& method,
                       const ArgsVector& args,
                       Reply* reply) {
    const dbus::ObjectPath no_prompt("/");
    if (method == Provider::kMethodReadAlias) {
      Answer(reply, dbus::ObjectPath(kCollectionPath));
    } else if (method == Provider::kMethodGet) {
      Answer(reply, dbus_utils::Variant::Wrap<"s">("Login"));
    } else if (method == Provider::kMethodUnlock) {
      Answer(reply, std::get<std::vector<dbus::ObjectPath>>(args[0]),
             no_prompt);
    } else if (method == Provider::kMethodOpenSession) {
      Answer(reply, dbus_utils::Variant::Wrap<"s">(""),
             dbus::ObjectPath(kSessionPath));
    } else if (method == Provider::kMethodSearchItems) {
      const auto& wanted = std::get<std::map<std::string, std::string>>(args[0])
                               .at(Provider::kApplicationAttributeKey);
      places_asked_.push_back(wanted);
      std::vector<dbus::ObjectPath> found;
      for (size_t i = 0; i < stored_.size(); ++i) {
        if (stored_[i].place == wanted) {
          found.push_back(PathOf(i));
        }
      }
      Answer(reply, found);
    } else if (method == Provider::kMethodGetSecrets) {
      std::map<dbus::ObjectPath, Secret> secrets;
      for (size_t i = 0; i < stored_.size(); ++i) {
        const auto& path = std::get<std::vector<dbus::ObjectPath>>(args[0])[0];
        if (path == PathOf(i)) {
          secrets[path] = {dbus::ObjectPath(kSessionPath), {},
                           std::vector<uint8_t>(stored_[i].secret.begin(),
                                                stored_[i].secret.end()),
                           Provider::kMimePlain};
        }
      }
      Answer(reply, secrets);
    } else if (method == Provider::kMethodCreateItem) {
      if (writes_ != Writes::kWork) {
        RespondWithError(reply);
        return;
      }
      // The mocks hand over a const Variant, which cannot be read, only
      // compared: so compare with each name an item could be given.
      const auto& properties =
          std::get<std::map<std::string, dbus_utils::Variant>>(args[0]);
      StoredKey item;
      for (const char* place : {Provider::kAppName, Provider::kOldAppName}) {
        if (properties.at(Provider::kSecretItemAttributesProperty) ==
            dbus_utils::Variant::Wrap<"a{ss}">(
                {{Provider::kApplicationAttributeKey, place},
                 {Provider::kSchemaAttributeKey,
                  Provider::kSchemaAttributeValue}})) {
          item.place = place;
        }
      }
      for (const char* label : {Provider::kKeyName, Provider::kOldKeyName}) {
        if (properties.at(Provider::kSecretItemLabelProperty) ==
            dbus_utils::Variant::Wrap<"s">(label)) {
          item.label = label;
        }
      }
      const auto& secret = std::get<2>(std::get<Secret>(args[1]));
      item.secret = std::string(secret.begin(), secret.end());
      stored_.push_back(std::move(item));
      Answer(reply, PathOf(stored_.size() - 1), no_prompt);
    } else if (method == Provider::kMethodClose) {
      Answer(reply);
    } else {
      ADD_FAILURE() << "unexpected call: " << method;
    }
  }

  void RespondWithError(Reply* reply) {
    dbus::MethodCall call(Provider::kSecretCollectionInterface,
                          Provider::kMethodCreateItem);
    call.SetSerial(1);
    auto error = dbus::ErrorResponse::FromMethodCall(
        &call,
        writes_ == Writes::kRefused ? DBUS_ERROR_FAILED : DBUS_ERROR_NO_REPLY,
        "");
    std::move(*reply).Run(nullptr, error.get());
  }

  void OnKWallet(const std::string& method,
                 const ArgsVector& args,
                 Reply* reply) {
    auto text = [&](size_t index) { return std::get<std::string>(args[index]); };
    auto find = [&] {
      places_asked_.push_back(text(1));
      return std::ranges::find_if(stored_, [&](const StoredKey& key) {
        return key.place == text(1) && key.label == text(2);
      });
    };
    if (method == Provider::kKWalletMethodIsEnabled) {
      Answer(reply, true);
    } else if (method == Provider::kKWalletMethodNetworkWallet) {
      Answer(reply, std::string(kNetworkWallet));
    } else if (method == Provider::kKWalletMethodOpenAsync) {
      Answer(reply, kTransactionId);
    } else if (method == Provider::kKWalletMethodHasFolder) {
      Answer(reply, std::ranges::contains(stored_, text(1), &StoredKey::place));
    } else if (method == Provider::kKWalletMethodCreateFolder) {
      Answer(reply, writes_ != Writes::kRefused);
    } else if (method == Provider::kKWalletMethodHasEntry) {
      Answer(reply, find() != stored_.end());
    } else if (method == Provider::kKWalletMethodReadPassword) {
      Answer(reply, find()->secret);
    } else if (method == Provider::kKWalletMethodWritePassword) {
      if (writes_ == Writes::kUnanswered) {
        RespondWithError(reply);
        return;
      }
      if (writes_ == Writes::kWork) {
        stored_.push_back({text(1), text(2), text(3)});
      }
      Answer(reply, writes_ == Writes::kWork ? 0 : -1);
    } else if (method == Provider::kKWalletMethodClose) {
      Answer(reply, 0);
    } else {
      ADD_FAILURE() << "unexpected call: " << method;
    }
  }

  scoped_refptr<NiceMock<dbus::MockBus>> bus_ =
      base::MakeRefCounted<NiceMock<dbus::MockBus>>(dbus::Bus::Options());
  std::map<std::string, scoped_refptr<Proxy>> proxies_;
  dbus::ObjectProxy::SignalCallback wallet_opened_;
};

TEST_P(GrowserSecretKeyTest, TheKeyCarriesOurName) {
  ASSERT_TRUE(GetKey(/*may_use_old_key=*/false));

  ASSERT_EQ(stored_.size(), 1u);
  EXPECT_EQ(stored_[0].label, "Growser Safe Storage");
  EXPECT_EQ(stored_[0].place, IsKWallet() ? "Growser Keys" : "growser");
}

TEST_P(GrowserSecretKeyTest, ANewUserNeverTouchesTheOldKey) {
  stored_ = {OldKey()};

  ASSERT_TRUE(GetKey(/*may_use_old_key=*/false));

  ASSERT_EQ(stored_.size(), 2u);
  EXPECT_EQ(stored_[0], OldKey());
  EXPECT_NE(stored_[1].secret, kOldSecret);
  EXPECT_EQ(stored_[1], OwnKey(stored_[1].secret));
  EXPECT_FALSE(std::ranges::contains(places_asked_, OldKey().place));
}

TEST_P(GrowserSecretKeyTest, TheOldKeyIsTakenOverOnce) {
  stored_ = {OldKey()};

  EXPECT_EQ(GetKey(/*may_use_old_key=*/true), KeyOf(kOldSecret));
  EXPECT_EQ(stored_, (std::vector<StoredKey>{OldKey(), OwnKey(kOldSecret)}));

  // From then on only our own is read, and nothing more is written.
  places_asked_.clear();
  EXPECT_EQ(GetKey(/*may_use_old_key=*/true), KeyOf(kOldSecret));
  EXPECT_EQ(stored_.size(), 2u);
  EXPECT_FALSE(std::ranges::contains(places_asked_, OldKey().place));
}

TEST_P(GrowserSecretKeyTest, OurOwnKeyGoesFirst) {
  stored_ = {OldKey(), OwnKey(kOwnSecret)};

  EXPECT_EQ(GetKey(/*may_use_old_key=*/true), KeyOf(kOwnSecret));
  EXPECT_EQ(stored_, (std::vector<StoredKey>{OldKey(), OwnKey(kOwnSecret)}));
}

TEST_P(GrowserSecretKeyTest, WithNoOldKeyAFreshOneIsMade) {
  ASSERT_TRUE(GetKey(/*may_use_old_key=*/true));

  ASSERT_EQ(stored_.size(), 1u);
  EXPECT_FALSE(stored_[0].secret.empty());
  EXPECT_EQ(stored_[0], OwnKey(stored_[0].secret));
}

TEST_P(GrowserSecretKeyTest, TheOldKeyServesWhenItCannotBeCopied) {
  stored_ = {OldKey()};
  for (Writes writes : {Writes::kRefused, Writes::kUnanswered}) {
    writes_ = writes;
    EXPECT_EQ(GetKey(/*may_use_old_key=*/true), KeyOf(kOldSecret));
    EXPECT_EQ(stored_, std::vector<StoredKey>{OldKey()});
  }
}

TEST_P(GrowserSecretKeyTest, WithNoOldKeyARefusedWriteIsAFailure) {
  writes_ = Writes::kRefused;
  EXPECT_FALSE(GetKey(/*may_use_old_key=*/true));
  EXPECT_FALSE(GetKey(/*may_use_old_key=*/false));
}

INSTANTIATE_TEST_SUITE_P(All,
                         GrowserSecretKeyTest,
                         testing::Values("gnome-libsecret", "kwallet6"));

}  // namespace os_crypt_async

namespace growser {

class GrowserLinuxKeyTest : public testing::Test {
 public:
  GrowserLinuxKeyTest() {
    EXPECT_TRUE(dir_.CreateUniqueTempDir());
    config_home_.emplace("XDG_CONFIG_HOME", dir_.GetPath().value());
    user_data_.emplace(chrome::DIR_USER_DATA,
                       dir_.GetPath().AppendASCII("user data"));
  }
  ~GrowserLinuxKeyTest() override {
    chrome::SetUsingDefaultUserDataDirectoryForTesting(std::nullopt);
  }

  // One start of the browser on the Local State file `name`.
  bool Start(const std::string& name) {
    auto registry = base::MakeRefCounted<PrefRegistrySimple>();
    registry->RegisterBooleanPref(kGrowserLinuxOwnKeyOnly, false);
    PrefServiceFactory factory;
    factory.SetUserPrefsFile(
        dir_.GetPath().AppendASCII(name),
        base::SequencedTaskRunner::GetCurrentDefault().get());
    std::unique_ptr<PrefService> local_state = factory.Create(registry);
    const bool answer = MayUseOldLinuxKey(*local_state);
    local_state->CommitPendingWrite();
    task_environment_.RunUntilIdle();
    return answer;
  }

  base::test::TaskEnvironment task_environment_;
  base::ScopedTempDir dir_;
  std::optional<base::ScopedEnvironmentVariableOverride> config_home_;
  std::optional<base::ScopedPathOverride> user_data_;
};

TEST_F(GrowserLinuxKeyTest, ANewInstallationNeverLooksForTheOldKey) {
  chrome::SetUsingDefaultUserDataDirectoryForTesting(true);
  EXPECT_FALSE(Start("new"));
  // The file exists at the second start; the answer stays.
  ASSERT_TRUE(base::PathExists(dir_.GetPath().AppendASCII("new")));
  EXPECT_FALSE(Start("new"));
}

TEST_F(GrowserLinuxKeyTest, AnExistingInstallationDoes) {
  chrome::SetUsingDefaultUserDataDirectoryForTesting(true);
  ASSERT_TRUE(base::WriteFile(dir_.GetPath().AppendASCII("old"), "{}"));
  EXPECT_TRUE(Start("old"));
}

TEST_F(GrowserLinuxKeyTest, AProfileThatLostItsLocalStateDoes) {
  chrome::SetUsingDefaultUserDataDirectoryForTesting(true);
  const base::FilePath profile =
      base::PathService::CheckedGet(chrome::DIR_USER_DATA)
          .AppendASCII(chrome::kInitialProfile);
  ASSERT_TRUE(base::CreateDirectory(profile));
  ASSERT_TRUE(
      base::WriteFile(profile.Append(chrome::kPreferencesFilename), "{}"));
  EXPECT_TRUE(Start("lost"));
}

TEST_F(GrowserLinuxKeyTest, ANewDirectoryBesideAnOldInstallationDoes) {
  chrome::SetUsingDefaultUserDataDirectoryForTesting(false);
  EXPECT_FALSE(Start("alone"));

  base::FilePath default_dir;
  ASSERT_TRUE(chrome::GetDefaultUserDataDirectory(&default_dir));
  ASSERT_TRUE(dir_.GetPath().IsParent(default_dir));
  ASSERT_TRUE(base::CreateDirectory(default_dir));
  const base::FilePath file = default_dir.Append(chrome::kLocalStateFilename);
  ASSERT_TRUE(base::WriteFile(file, "{}"));
  EXPECT_TRUE(Start("beside old"));

  // Beside a new installation it is a new person's too.
  ASSERT_TRUE(
      base::WriteFile(file, R"({"growser":{"linux_own_key_only":true}})"));
  EXPECT_FALSE(Start("beside new"));
}

}  // namespace growser
