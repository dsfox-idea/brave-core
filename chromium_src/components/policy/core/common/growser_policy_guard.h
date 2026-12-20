// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef COMPONENTS_POLICY_CORE_COMMON_GROWSER_POLICY_GUARD_H_
#define COMPONENTS_POLICY_CORE_COMMON_GROWSER_POLICY_GUARD_H_

#include <string_view>

#include "base/containers/fixed_flat_set.h"
#include "base/strings/string_util.h"
#include "base/values.h"

namespace policy {

// Unforced CFPreferences can be supplied by the logged-in user. Check their
// direction before publishing them, even on an otherwise managed machine.
// Use schema names because some policies exist only on particular channels.
inline bool IsUnsafeUserPolicy(std::string_view name, const base::Value& value) {
  static constexpr auto require_true = base::MakeFixedFlatSet<std::string_view>({
      "AccessControlAllowMethodsInCORSPreflightSpecConformant",
      "AudioSandboxEnabled",
      "CORSNonWildcardRequestHeadersSupport",
      "ChromeRootStoreEnabled",
      "CommandLineFlagSecurityWarningsEnabled",
      "DataUrlInWebWorkerOpaqueOriginEnabled",
      "EnableOnlineRevocationChecks",
      "HttpsUpgradesEnabled",
      "InsecureFormsWarningsEnabled",
      "LocalNetworkAccessRestrictionsEnabled",
      "MixedContentAutoupgradeEnabled",
      "NetworkServiceSandboxEnabled",
      "OriginAgentClusterDefaultEnabled",
      "OriginKeyedProcessesEnabled",
      "PrivateNetworkAccessRestrictionsEnabled",
      "ProcessIsolationEnabled",
      "RequireOnlineRevocationChecksForLocalAnchors",
      "SafeBrowsingEnabled",
      "SandboxExternalProtocolBlocked",
      "SitePerProcess",
      "StrictMimetypeCheckForWorkerScriptsEnabled",
      "TLS13HardeningForLocalAnchorsEnabled",
  });
  if (require_true.contains(name)) {
    return !value.is_bool() || !value.GetBool();
  }

  static constexpr auto require_false = base::MakeFixedFlatSet<std::string_view>({
      "AllowCrossOriginAuthPrompt",
      "AllowWebAuthnWithBrokenTlsCerts",
      "BasicAuthOverHttpEnabled",
      "CAPlatformIntegrationEnabled",
      "CorsLegacyModeEnabled",
      "EnableUnsafeSwiftShader",
      "ExtensionAllowInsecureUpdates",
      "ForceNetworkInProcess",
      "InsecureHashesInTLSHandshakesEnabled",
      "InsecurePrivateNetworkRequestsAllowed",
      "LocalNetworkAccessPermissionsPolicyDefaultEnabled",
      "LocalNetworkAccessRestrictionsTemporaryOptOut",
      "RemoteDebuggingAllowed",
      "SSLErrorOverrideAllowed",
      "SharedArrayBufferUnrestrictedAccessAllowed",
      "WebRtcEventLogCollectionAllowed",
      "WebRtcTextLogCollectionAllowed",
  });
  if (require_false.contains(name)) {
    return !value.is_bool() || value.GetBool();
  }

  static constexpr auto exceptions = base::MakeFixedFlatSet<std::string_view>({
      "BraveShieldsDisabledForUrls",
      "CACertificates",
      "CACertificatesWithConstraints",
      "CertificateTransparencyEnforcementDisabledForCas",
      "CertificateTransparencyEnforcementDisabledForLegacyCas",
      "CertificateTransparencyEnforcementDisabledForUrls",
      "ExplicitlyAllowedNetworkPorts",
      "HSTSPolicyBypassList",
      "HttpAllowlist",
      "InsecureContentAllowedForUrls",
      "InsecurePrivateNetworkRequestsAllowedForUrls",
      "LocalNetworkAccessAllowedForUrls",
      "LocalNetworkAccessIpAddressSpaceOverrides",
      "LocalNetworkAllowedForUrls",
      "LoopbackNetworkAllowedForUrls",
      "OverrideSecurityRestrictionsOnInsecureOrigin",
      "SSLErrorOverrideAllowedForOrigins",
      "SafeBrowsingAllowlistDomains",
      "UnsafelyTreatInsecureOriginAsSecure",
      "WebRtcDiagnosticLogCollectionAllowedForOrigins",
  });
  if (exceptions.contains(name)) {
    return !value.is_list() || !value.GetList().empty();
  }

  if (name == "IsolateOrigins") {
    return !value.is_string() ||
           base::TrimWhitespaceASCII(value.GetString(), base::TRIM_ALL).empty();
  }
  if (name == "DefaultInsecureContentSetting") {
    return !value.is_int() || value.GetInt() != 2;  // Block mixed content.
  }
  if (name == "DefaultBraveHttpsUpgradeSetting") {
    return !value.is_int() || value.GetInt() == 1;  // Disabled.
  }
  if (name == "SafeBrowsingProtectionLevel") {
    return !value.is_int() || value.GetInt() == 0;
  }
  if (name == "HttpsOnlyMode") {
    return !value.is_string() || value.GetString() == "disallowed";
  }
  return false;
}

}  // namespace policy

#endif  // COMPONENTS_POLICY_CORE_COMMON_GROWSER_POLICY_GUARD_H_
