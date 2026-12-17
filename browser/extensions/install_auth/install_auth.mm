// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#include "brave/browser/extensions/install_auth/install_auth.h"

#import <LocalAuthentication/LocalAuthentication.h>

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/sys_string_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/bind_post_task.h"
#include "brave/grit/brave_generated_resources.h"
#include "extensions/common/extension.h"
#include "extensions/common/manifest_handlers/permissions_parser.h"
#include "extensions/common/permissions/permission_set.h"
#include "ui/base/l10n/l10n_util.h"

namespace extensions::install_auth {

bool RequestsSensitiveAccess(const PermissionSet& requested,
                             const PermissionSet* previous) {
  auto added = previous ? PermissionSet::CreateDifference(requested, *previous)
                        : nullptr;
  const PermissionSet& permissions = added ? *added : requested;
  // Includes explicit host access and the match patterns of content scripts.
  if (!permissions.effective_hosts().is_empty()) {
    return true;
  }
  using Id = mojom::APIPermissionID;
  for (const auto* permission : permissions.apis()) {
    switch (permission->id()) {
      case Id::kAccessibilityFeaturesRead:
      case Id::kAccessibilityFeaturesModify:
      case Id::kFontSettings:
      case Id::kPower:
      case Id::kProcesses:
      case Id::kSystemCpu:
      case Id::kSystemMemory:
      case Id::kSystemDisplay:
      case Id::kSystemStorage:
      case Id::kSystemNetwork:
      case Id::kDns:
      case Id::kMDns:
      case Id::kEnterpriseDeviceAttributes:
      case Id::kEnterpriseNetworkingAttributes:
      case Id::kEnterprisePlatformKeys:
      case Id::kEnterpriseWebrtc:
      case Id::kPlatformKeys:
      case Id::kCertificateProvider:
      case Id::kVpnProvider:
      case Id::kPrinting:
      case Id::kPrintingMetrics:
      case Id::kEnterpriseHardwarePlatform:
      case Id::kEnterpriseReportingPrivate:
      case Id::kFileSystem:
      case Id::kFileSystemRequestFileSystem:
      case Id::kFileSystemWrite:
      case Id::kFileSystemDirectory:
      case Id::kFileSystemRetainEntries:
      case Id::kSocket:
      case Id::kHid:
      case Id::kBluetooth:
      case Id::kBluetoothSocket:
      case Id::kBluetoothLowEnergy:
      case Id::kAudio:
      case Id::kUsbDevice:
      case Id::kUsb:
      case Id::kSerial:
      case Id::kTabGroups:
      case Id::kFavicon:
      case Id::kOffscreen:
      case Id::kDeclarativeWebRequest:
      case Id::kHomepage:
      case Id::kSearchProvider:
      case Id::kStartupPages:
      case Id::kActiveTab:
      case Id::kScripting:
      case Id::kUserScripts:
      case Id::kDevtools:
      case Id::kTab:
      case Id::kTabCapture:
      case Id::kDesktopCapture:
      case Id::kPageCapture:
      case Id::kAudioCapture:
      case Id::kVideoCapture:
      case Id::kGeolocation:
      case Id::kClipboardRead:
      case Id::kClipboardWrite:
      case Id::kHistory:
      case Id::kBookmark:
      case Id::kBrowsingData:
      case Id::kSessions:
      case Id::kTopSites:
      case Id::kReadingList:
      case Id::kDownloads:
      case Id::kDownloadsOpen:
      case Id::kIdentity:
      case Id::kIdentityEmail:
      case Id::kNativeMessaging:
      case Id::kManagement:
      case Id::kPrivacy:
      case Id::kContentSettings:
      case Id::kProxy:
      case Id::kWebNavigation:
      case Id::kWebAuthenticationProxy:
      case Id::kDeclarativeNetRequest:
      case Id::kDeclarativeNetRequestFeedback:
      case Id::kDeclarativeNetRequestWithHostAccess:
      case Id::kCookie:
      case Id::kDebugger:
      case Id::kWebRequest:
      case Id::kWebRequestBlocking:
      case Id::kWebRequestAuthProvider:
        return true;
      default:
        break;
    }
  }
  return false;
}

bool RequiresTouchId(const Extension& candidate, const Extension* installed) {
  if (Manifest::IsComponentLocation(candidate.location())) {
    return false;
  }
  const auto& required = PermissionsParser::GetRequiredPermissions(&candidate);
  const auto& optional = PermissionsParser::GetOptionalPermissions(&candidate);
  // Compare separately so promoting an optional grant to required also prompts.
  return RequestsSensitiveAccess(
             required,
             installed ? &PermissionsParser::GetRequiredPermissions(installed)
                       : nullptr) ||
         RequestsSensitiveAccess(
             optional,
             installed ? &PermissionsParser::GetOptionalPermissions(installed)
                       : nullptr);
}

base::OnceClosure Authenticate(const Extension& candidate,
                               base::OnceCallback<void(bool)> reply) {
  NSString* reason = base::SysUTF16ToNSString(
      l10n_util::GetStringFUTF16(IDS_GROWSER_EXTENSION_TOUCH_ID_REASON,
                                 base::UTF8ToUTF16(candidate.name())));
  return internal::AuthenticateWithContext([[LAContext alloc] init], reason,
                                           std::move(reply));
}

base::OnceClosure internal::AuthenticateWithContext(
    LAContext* context,
    NSString* reason,
    base::OnceCallback<void(bool)> reply) {
  __block auto complete = base::BindPostTaskToCurrentDefault(std::move(reply));
  context.localizedFallbackTitle = @"";
  const LAPolicy policy = LAPolicyDeviceOwnerAuthenticationWithBiometrics;
  if (![context canEvaluatePolicy:policy error:nil] ||
      context.biometryType != LABiometryTypeTouchID) {
    std::move(complete).Run(false);
    return {};
  }
  [context evaluatePolicy:policy
          localizedReason:reason
                    reply:^(BOOL success, NSError* error) {
                      std::move(complete).Run(success);
                    }];
  return base::BindOnce(^{
    [context invalidate];
  });
}

std::u16string FailureMessage() {
  return l10n_util::GetStringUTF16(IDS_GROWSER_EXTENSION_TOUCH_ID_FAILED);
}

}  // namespace extensions::install_auth
