// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/extensions/install_auth/install_auth.h"

#import <LocalAuthentication/LocalAuthentication.h>

#include "base/test/task_environment.h"
#include "base/test/test_future.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_builder.h"
#include "extensions/common/permissions/permission_set.h"
#include "testing/gtest/include/gtest/gtest.h"

@interface GrowserInstallTestContext : LAContext
@property(nonatomic) BOOL available;
@property(nonatomic) BOOL approved;
@property(nonatomic) BOOL invalidated;
@property(nonatomic) BOOL evaluated;
@property(nonatomic) BOOL noTouchId;
@property(nonatomic) BOOL deferReply;
@property(nonatomic, copy) void (^pendingReply)(BOOL, NSError*);
@end

@implementation GrowserInstallTestContext
@synthesize available = _available;
@synthesize approved = _approved;
@synthesize invalidated = _invalidated;
@synthesize evaluated = _evaluated;
@synthesize noTouchId = _noTouchId;
@synthesize deferReply = _deferReply;
@synthesize pendingReply = _pendingReply;

- (BOOL)canEvaluatePolicy:(LAPolicy)policy error:(NSError**)error {
  EXPECT_EQ(policy, LAPolicyDeviceOwnerAuthenticationWithBiometrics);
  return self.available;
}
- (LABiometryType)biometryType {
  return self.noTouchId ? LABiometryTypeNone : LABiometryTypeTouchID;
}
- (void)evaluatePolicy:(LAPolicy)policy
       localizedReason:(NSString*)reason
                 reply:(void (^)(BOOL, NSError*))reply {
  EXPECT_EQ(policy, LAPolicyDeviceOwnerAuthenticationWithBiometrics);
  EXPECT_EQ(self.localizedFallbackTitle.length, 0u);
  self.evaluated = YES;
  if (self.deferReply) {
    self.pendingReply = reply;
    return;
  }
  reply(self.approved, nil);
}
- (void)invalidate {
  self.invalidated = YES;
  if (self.pendingReply) {
    self.pendingReply(NO, nil);
    self.pendingReply = nil;
  }
}
@end

namespace extensions::install_auth {
namespace {

TEST(GrowserInstallAuth, SensitivePermissionsAndOrdinaryStorage) {
  using Id = mojom::APIPermissionID;
  for (Id id : {Id::kScripting, Id::kActiveTab, Id::kTab, Id::kHistory,
                Id::kNativeMessaging, Id::kUserScripts, Id::kClipboardRead,
                Id::kSystemCpu, Id::kSystemMemory, Id::kSystemDisplay,
                Id::kSystemStorage, Id::kPower, Id::kFontSettings,
                Id::kAccessibilityFeaturesRead,
                Id::kAccessibilityFeaturesModify, Id::kStorage}) {
    APIPermissionSet apis;
    apis.insert(id);
    PermissionSet requested;
    requested.SetAPIPermissions(std::move(apis));
    EXPECT_EQ(RequestsSensitiveAccess(requested, nullptr), id != Id::kStorage);
    EXPECT_FALSE(RequestsSensitiveAccess(requested, &requested));
  }
}

TEST(GrowserInstallAuth, PageAccessAndContentScriptMatches) {
  PermissionSet page;
  URLPatternSet hosts;
  hosts.AddPattern(
      URLPattern(URLPattern::SCHEME_HTTPS, "https://example.org/*"));
  page.SetExplicitHosts(hosts.Clone());
  PermissionSet scripts;
  scripts.SetScriptableHosts(hosts.Clone());
  EXPECT_TRUE(RequestsSensitiveAccess(page, nullptr));
  EXPECT_TRUE(RequestsSensitiveAccess(scripts, nullptr));
  EXPECT_FALSE(RequestsSensitiveAccess(page, &page));
  PermissionSet expanded;
  hosts.AddPattern(
      URLPattern(URLPattern::SCHEME_HTTPS, "https://example.net/*"));
  expanded.SetExplicitHosts(std::move(hosts));
  EXPECT_TRUE(RequestsSensitiveAccess(expanded, &page));
}

TEST(GrowserInstallAuth, WebRequestRequiresApprovalWithoutHostGrants) {
  base::test::TaskEnvironment env;
  auto basic = ExtensionBuilder("Example").AddAPIPermission("storage").Build();
  for (const char* permission : {"webRequest", "webRequestAuthProvider"}) {
    SCOPED_TRACE(permission);
    auto optional =
        ExtensionBuilder("Example").AddOptionalAPIPermission(permission).Build();
    auto required =
        ExtensionBuilder("Example").AddAPIPermission(permission).Build();
    EXPECT_TRUE(RequiresTouchId(*required, nullptr));
    EXPECT_TRUE(RequiresTouchId(*optional, nullptr));
    EXPECT_TRUE(RequiresTouchId(*required, basic.get()));
    EXPECT_TRUE(RequiresTouchId(*optional, basic.get()));
    EXPECT_TRUE(RequiresTouchId(*required, optional.get()));
    EXPECT_FALSE(RequiresTouchId(*required, required.get()));
  }
}

TEST(GrowserInstallAuth, ParsedInstallAndUpdateManifests) {
  base::test::TaskEnvironment env;
  auto basic = ExtensionBuilder("Example").AddAPIPermission("storage").Build();
  auto optional = ExtensionBuilder("Example")
                      .AddOptionalAPIPermission("system.storage")
                      .Build();
  auto required = ExtensionBuilder("Example")
                      .AddAPIPermission("system.storage")
                      .SetVersion("2.0")
                      .Build();
  auto unchanged = ExtensionBuilder("Example")
                       .AddAPIPermission("system.storage")
                       .SetVersion("3.0")
                       .Build();
  EXPECT_FALSE(RequiresTouchId(*basic, nullptr));
  EXPECT_TRUE(RequiresTouchId(*optional, nullptr));
  EXPECT_TRUE(RequiresTouchId(*required, nullptr));
  EXPECT_TRUE(RequiresTouchId(*optional, basic.get()));
  EXPECT_TRUE(RequiresTouchId(*required, optional.get()));
  EXPECT_FALSE(RequiresTouchId(*unchanged, required.get()));
  EXPECT_FALSE(RequiresTouchId(*basic, required.get()));
}

TEST(GrowserInstallAuth, PolicyInstallStillRequiresApproval) {
  base::test::TaskEnvironment env;
  using Location = mojom::ManifestLocation;
  for (auto location :
       {Location::kExternalPolicy, Location::kExternalPolicyDownload,
        Location::kExternalPref, Location::kComponent}) {
    auto candidate = ExtensionBuilder("Example")
                         .SetLocation(location)
                         .AddAPIPermission("system.storage")
                         .Build();
    EXPECT_EQ(RequiresTouchId(*candidate, nullptr),
              location != Location::kComponent);
  }
}

TEST(GrowserInstallAuth, ParsedPageAccessEscalation) {
  base::test::TaskEnvironment env;
  auto page = ExtensionBuilder("Example")
                  .AddOptionalHostPermission("https://example.org/*")
                  .Build();
  auto script = ExtensionBuilder("Example")
                    .AddContentScript("script.js", {"https://example.org/*"})
                    .Build();
  EXPECT_TRUE(RequiresTouchId(*page, nullptr));
  EXPECT_TRUE(RequiresTouchId(*script, nullptr));
  EXPECT_TRUE(RequiresTouchId(*script, page.get()));
  EXPECT_FALSE(RequiresTouchId(*script, script.get()));
}

TEST(GrowserInstallAuth, OtherBiometryCannotApprove) {
  base::test::TaskEnvironment env;
  auto* context = [[GrowserInstallTestContext alloc] init];
  context.available = YES;
  context.noTouchId = YES;
  base::test::TestFuture<bool> result;
  auto cancel =
      internal::AuthenticateWithContext(context, @"test", result.GetCallback());
  EXPECT_FALSE(cancel);
  EXPECT_FALSE(context.evaluated);
  EXPECT_FALSE(result.Get());
}

TEST(GrowserInstallAuth, CancellingPendingPromptRejectsInstall) {
  base::test::TaskEnvironment env;
  auto* context = [[GrowserInstallTestContext alloc] init];
  context.available = YES;
  context.deferReply = YES;
  base::test::TestFuture<bool> result;
  auto cancel =
      internal::AuthenticateWithContext(context, @"test", result.GetCallback());
  ASSERT_TRUE(cancel);
  ASSERT_FALSE(result.IsReady());
  std::move(cancel).Run();
  EXPECT_TRUE(context.invalidated);
  EXPECT_FALSE(result.IsReady());
  EXPECT_FALSE(result.Get());
}

TEST(GrowserInstallAuth, MissingBiometricsFailsClosed) {
  base::test::TaskEnvironment env;
  auto* context = [[GrowserInstallTestContext alloc] init];
  base::test::TestFuture<bool> result;
  auto cancel =
      internal::AuthenticateWithContext(context, @"test", result.GetCallback());
  EXPECT_FALSE(cancel);
  EXPECT_FALSE(context.evaluated);
  EXPECT_FALSE(result.IsReady());
  EXPECT_FALSE(result.Get());
}

TEST(GrowserInstallAuth, OnlySuccessfulBiometricsApprove) {
  base::test::TaskEnvironment env;
  for (bool approved : {true, false}) {
    auto* context = [[GrowserInstallTestContext alloc] init];
    context.available = YES;
    context.approved = approved;
    base::test::TestFuture<bool> result;
    auto cancel = internal::AuthenticateWithContext(context, @"test",
                                                    result.GetCallback());
    ASSERT_TRUE(cancel);
    EXPECT_TRUE(context.evaluated);
    EXPECT_FALSE(result.IsReady());
    EXPECT_EQ(approved, result.Get());
    std::move(cancel).Run();
    EXPECT_TRUE(context.invalidated);
  }
}

}  // namespace
}  // namespace extensions::install_auth
