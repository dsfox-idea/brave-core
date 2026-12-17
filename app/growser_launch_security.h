// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef BRAVE_APP_GROWSER_LAUNCH_SECURITY_H_
#define BRAVE_APP_GROWSER_LAUNCH_SECURITY_H_

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>

#include "base/command_line.h"
#include "base/feature_list.h"
#include "base/strings/escape.h"
#include "base/strings/string_util.h"

namespace growser::launch_security {

inline bool UnsafeFeature(std::string_view feature, bool enable) {
  // Use Chromium's parser for enabled features so study, group and parameter
  // syntax cannot change the identity after the launch check.
  std::string parsed_name;
  if (enable) {
    std::string study, group, params;
    if (!base::FeatureList::ParseEnableFeatureString(
            feature, &parsed_name, &study, &group, &params)) {
      return true;
    }
    feature = parsed_name;
  }
  auto name = base::TrimWhitespaceASCII(
      feature.substr(0, feature.find('<')), base::TRIM_ALL);
  if (name.starts_with('*')) {
    name.remove_prefix(1);
  }
  if (enable) {
    return name == "NetworkServiceInProcess" || name == "TestRootStore" ||
           name == "IsolatedWebAppDevMode" ||
           name == "ExcludeAdsFromOriginIsolation" ||
           name == "AllowUnsafeRedirectSchemesForManualMode" ||
           name == "AllowSameOriginCredentialsWithDisableWebSecurity" ||
           name == "TimeLimitedInsecureCookies" ||
           name == "BypassPepcSecurityForTesting" ||
           name == "UnsafeUnboundedElementOnTheOpenWeb" ||
           name == "UnsafeEscapingUnboundedElementOnTheOpenWeb" ||
           name == "SiteIsolationMemoryThresholds" ||
           name.starts_with("LocalNetworkAccessChecks");
  }
  return name.ends_with("Sandbox") || name.ends_with("SandboxHardening") ||
         name.starts_with("SiteIsolation") || name == "SitePerProcess" ||
         name == "IsolateOrigins" || name == "IsolateSandboxedIframes" ||
         name == "StrictOriginIsolation" ||
         name == "OriginKeyedProcessesByDefault" ||
         name == "OriginAgentClusterDefaultEnabled" ||
         name.starts_with("LocalNetworkAccess") ||
         name.starts_with("PrivateNetworkAccess") ||
         name == "OriginIsolationHeader" || name == "DocumentIsolationPolicy" ||
         name == "EnforceIsolatedWorldOriginLock" ||
         name == "BlockSecurityHeaderRemovalOnRedirect" ||
         name.starts_with("BlockInvalidOriginHeader") ||
         name == "CorsNonWildcardRequestHeadersSupport" ||
         name == "DisallowInterventionInCorsSafelistedHeaders" ||
         name == "SplitAuthCacheByNetworkIsolationKey" ||
         name == "SplitCacheByNetworkIsolationKey" ||
         name == "PartitionConnectionsByNetworkIsolationKey" ||
         name == "OutOfBlinkCors" || name == "OpaqueResponseBlocking" ||
         name == "CrossOriginOpenerPolicy" ||
         name == "CrossOriginEmbedderPolicy" ||
         name == "CertificateTransparency" ||
         name == "EnforceCTForKnownRoots" || name == "UseKeychainKeyProvider" ||
         name == "KeychainKeyProviderUserDataDirProtection";
}

inline bool IsExtensionPackage(std::string_view arg) {
  const auto ends_in_crx = [](std::string_view path) {
    return base::EndsWith(path, ".crx", base::CompareCase::INSENSITIVE_ASCII);
  };
  // Local filenames can contain literal query and fragment delimiters.
  if (arg.find("://") == arg.npos && ends_in_crx(arg)) {
    return true;
  }
  return ends_in_crx(base::UnescapeBinaryURLComponent(
      arg.substr(0, arg.find_first_of("?#"))));
}

inline bool UnsafeSwitch(std::string_view name, std::string_view value) {
  if (name == "enable-features" || name == "disable-features") {
    for (auto feature : base::FeatureList::SplitFeatureListString(value)) {
      if (UnsafeFeature(feature, name == "enable-features")) {
        return true;
      }
    }
    return false;
  }
  static constexpr std::string_view blocked[] = {
      "headless",
      "dump-dom",
      "print-to-pdf",
      "print-to-pdf-no-header",
      "screenshot",
      "no-sandbox",
      "no-zygote-sandbox",
      "allow-sandbox-debugging",
      "allow-third-party-modules",
      "single-process",
      "in-process-gpu",
      "renderer-cmd-prefix",
      "utility-cmd-prefix",
      "gpu-launcher",
      "browser-subprocess-path",
      "service-sandbox-type",
      "disable-site-isolation",
      "disable-site-isolation-trials",
      "disable-site-isolation-for-policy",
      "disable-web-security",
      "allow-http-screen-capture",
      "allow-cross-origin-auth-prompt",
      "use-fake-ui-for-media-stream",
      "use-fake-device-for-media-stream",
      "local-network-access-permissions-policy-default-enabled",
      "unsafely-allow-protected-media-identifier-for-domain",
      "allow-file-access-from-files",
      "allow-running-insecure-content",
      "unsafely-treat-insecure-origin-as-secure",
      "allow-insecure-localhost",
      "ignore-certificate-errors",
      "test-crs-constraints",
      "ignore-certificate-errors-spki-list",
      "gpu-sandbox-allow-sysv-shm",
      "use-mock-cert-verifier-for-testing",
      "mock-cert-verifier-default-result-for-testing",
      "webtransport-developer-mode",
      "disable-webrtc-encryption",
      "enable-unsafe-swiftshader",
      "enable-unsafe-webgpu",
      "extensions-on-chrome-urls",
      "extensions-on-extension-urls",
      "allowlisted-extension-id",
      "allow-unsafe-devtools-remote-file-loading",
      "unsafely-disable-devtools-self-xss-warnings",
      "shared-array-buffer-unrestricted-access-allowed",
      "blink-settings",
      "enable-blink-features",
      "disable-blink-features",
      "js-flags",
      "disable-ipc-flooding-protection",
      "ignore-bad-message-for-testing",
      "host-rules",
      "host-resolver-rules",
      "translate-security-origin",
      "log-net-log",
      "ssl-key-log-file",
      "vmodule",
      "webrtc-event-logging",
      "trace-startup",
      "trace-config-file",
      "trace-startup-file",
      "force-fieldtrials",
      "force-fieldtrial-params",
      "variations-pr",
      "accept-empty-variations-seed-signature",
      "variations-test-seed-path",
      "use-mock-keychain",
      "remote-debugging-port",
      "remote-debugging-pipe",
      "load-extension",
      "load-apps",
      "load-and-launch-app",
      "install-chrome-app",
      "load-signin-profile-test-extension",
      "load-guest-mode-test-extension",
      "enable-hangout-services-extension-for-testing",
      "allow-unpacked-perfetto-extension",
      "enable-webharvester",
      "apps-gallery-url",
      "apps-gallery-download-url",
      "apps-gallery-update-url",
      "extensions-install-verification",
      "extensions-not-webstore",
      "disable-extensions-except"};
  return (name == "app" && IsExtensionPackage(value)) ||
         std::ranges::find(blocked, name) != std::end(blocked) ||
         (name.starts_with("disable-") && name.ends_with("-sandbox")) ||
         name.starts_with("net-log-") || (name == "v" && value != "0") ||
         (name == "log-level" && value.starts_with("-"));
}

// Inspect every occurrence, including duplicate switches. Chromium has already
// normalized argv. Arguments after the switch terminator are ordinary data.
inline bool Reject(const base::CommandLine& command_line) {
  bool parse_switches = true;
  const auto& argv = command_line.argv();
  for (size_t i = 1; i < argv.size(); ++i) {
    std::string_view arg = argv[i];
    if (parse_switches && arg == "--") {
      parse_switches = false;
      continue;
    }
    if (!parse_switches || !arg.starts_with('-')) {
      if (IsExtensionPackage(arg)) {
        return true;
      }
      continue;
    }
    arg.remove_prefix(arg.starts_with("--") ? 2 : 1);
    const size_t eq = arg.find('=');
    if (UnsafeSwitch(arg.substr(0, eq), eq == arg.npos ? std::string_view()
                                                       : arg.substr(eq + 1))) {
      return true;
    }
  }
  return false;
}

inline bool RejectInitialLaunch(const base::CommandLine& command_line,
                                bool has_tls_key_log) {
  // Chromium adds its own origin-trial key before forwarding a second launch.
  return has_tls_key_log || command_line.HasSwitch("origin-trial-public-key") ||
         Reject(command_line);
}

}  // namespace growser::launch_security

#endif  // BRAVE_APP_GROWSER_LAUNCH_SECURITY_H_
