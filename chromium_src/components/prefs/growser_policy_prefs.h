// Copyright (c) 2026 The Growser Authors. All rights reserved.
// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this file,
// You can obtain one at https://mozilla.org/MPL/2.0/.

#ifndef COMPONENTS_PREFS_GROWSER_POLICY_PREFS_H_
#define COMPONENTS_PREFS_GROWSER_POLICY_PREFS_H_

#include <string_view>

#include "base/containers/fixed_flat_set.h"

// These are the internal preference paths of security settings reserved for policy. They
// must not be supplied by editing Local State or Preferences directly. Keep
// the managed, recommended and default stores in their normal priority order.
// The prefs layer cannot depend on Chrome's or policy's pref_names targets.
inline bool IsGrowserPolicyOnlyPref(std::string_view name) {
  static constexpr auto names = base::MakeFixedFlatSet<std::string_view>({
      "access_control_allow_methods_in_cors_preflight_spec_conformant",
      "auth.allow_cross_origin_prompt",
      "auth.basic_over_http_enabled",
      "browser.command_line_flag_security_warnings_enabled",
      "certificate_transparency.excluded_hosts",
      "certificate_transparency.excluded_spkis",
      "certificates.ca_certificates",
      "certificates.ca_certificates_with_constraints",
      "certificates.ca_platform_integration_enabled",
      "cors_non_wildcard_request_headers_support",
      "enable_unsafe_swiftshader",
      "hsts.policy.upgrade_bypass_list",
      "https_upgrades.policy.http_allowlist",
      "https_upgrades.policy.upgrades_enabled",
      "managed_local_network_access_ip_address_space_overrides",
      "managed_local_network_access_restrictions_temporary_opt_out",
      "net.explicitly_allowed_network_ports",
      "net.network_service_sandbox",
      "origin_agent_cluster_default_enabled",
      "policy.local_network_access_permissions_policy_default_enabled",
      "profile.managed_default_content_settings.insecure_content",
      "profile.managed_insecure_content_allowed_for_urls",
      "profile.managed_local_network_access_allowed_for_urls",
      "profile.managed_local_network_allowed_for_urls",
      "profile.managed_loopback_network_allowed_for_urls",
      "profile.sandbox_external_protocol_blocked",
      "profile.shared_array_buffer_unrestricted_access_allowed",
      "site_isolation.isolate_origins",
      "site_isolation.origin_keyed_processes_enabled",
      "site_isolation.site_per_process",
      "ssl.error_override_allowed",
      "ssl.error_override_allowed_for_origins",
      "ssl.rev_checking.enabled",
      "ssl.rev_checking.required_for_local_anchors",
      "ssl.version_max",
      "ssl.version_min",
      "strict_mime_type_check_for_worker_scripts_enabled",
      "unsafely_treat_insecure_origin_as_secure",
      "webauthn.allow_with_broken_certs",
      "webkit.webprefs.allow_running_insecure_content",
      "webkit.webprefs.dom_paste_enabled",
      "webkit.webprefs.javascript_can_access_clipboard",
      "webkit.webprefs.web_security_enabled",
      "webrtc.diagnostic_log_collection_allowed_for_origins",
      "webrtc.event_logs_collection",
      "webrtc.text_log_collection_allowed",
      "worker.data_url_in_web_worker_opaque_origin_enabled",
  });
  return names.contains(name);
}

#endif  // COMPONENTS_PREFS_GROWSER_POLICY_PREFS_H_
