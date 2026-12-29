/* Copyright (c) 2026 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "brave/components/growser_ru_trust/ru_trust_anchors.h"

#include <functional>
#include <set>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/logging.h"
#include "base/strings/string_util.h"
#include "brave/components/growser_ru_trust/ru_trust_updater.h"
#include "components/prefs/pref_service.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"

namespace growser_ru_trust {

namespace {

// "Russian Trusted Root CA" (the Ministry of Digital Development root),
// RSA-4096 / SHA-256, valid 2022-03-01 to 2032-02-27, SHA-256 fingerprint:
// D2:6D:2D:02:31:B7:C3:9F:92:CC:73:85:12:BA:54:10:35:19:E4:40:5D:68:B5:BD:70:3E:97:88:CA:8E:CF:31
// Source: https://gu-st.ru/content/lending/russian_trusted_root_ca_pem.crt
constexpr std::string_view kRussianTrustedRootCaBase64 =
    "MIIFwjCCA6qgAwIBAgICEAAwDQYJKoZIhvcNAQELBQAwcDELMAkGA1UEBhMCUlUxPzA9BgNVBAoMNlRoZSBNaW5pc3RyeSBvZiBEaWdpdGFsIERldmVsb3BtZW50IGFuZCBDb21tdW5pY2F0aW9uczEgMB4GA1UEAwwXUnVzc2lhbiBUcnVzdGVkIFJvb3QgQ0EwHhcNMjIwMzAxMjEwNDE1WhcNMzIwMjI3MjEwNDE1WjBwMQswCQYDVQQGEwJSVTE/MD0GA1UECgw2VGhlIE1pbmlzdHJ5IG9mIERpZ2l0YWwgRGV2ZWxvcG1lbnQgYW5kIENvbW11bmljYXRpb25zMSAwHgYDVQQDDBdSdXNzaWFuIFRydXN0ZWQgUm9vdCBDQTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAMfFOZ8pUAL3+r2nqqE0Zp52selXsKGFYoG0GM5bwz1bSFtCt+AZQMhkWQheI3poZAToYJu69pHLKS6QXBiwBC1cvzYmUYKMYZC7jE5YhEU2bSL0mX7NaMxMDmH2/NwuOVRj8OImVa5s1F4Uzn4Kv3PFlDBjjSjXKVY9kmjUBsXQrIHeaqmUIsPIlNWUnimXS0I0abExqkbdrXbXYwCOXhOO2pDUx3ckmJlCMUGacUTnylyQW2VsJIyIGA8V0xzdaeUXg0VZ6ZmNUr5YBer/EAOLPb8NYpsAhJe2mXjMB/J9HNsoFMBFJ0lLOT/+dQvjbdRZoOT8eqJpWnVDU+QL/qEZnz57N88OWM3rabJkRNdU/Z7x5SFIM9FrqtN8xewsiBWBI0K6XFuOBOTD4V08o4TzJ8+Ccq5XlCUW2L48pZNCYuBDfBh7FxkB7qDgGDiaftEkZZfApRg2E+M9G8wkNKTPLDc4wH0FDTijhgxR3Y4PiS1HL2Zhw7bD3CbslmEGgfnnZojNkJtcLeBHBLa52/dSwNU4WWLubaYSiAmA9IUMX1/RpfpxOxd4Ykmhz97oFbUaDJFipIggx5sXePAlkTdWnv+RWBxlJwMQ25oEHmRguNYf4Zr/Rxr9cS93Y+mdXIZaBEE0KS2iLRqaOiWBki9IMQU4phqPOBAaG7A+eP8PAgMBAAGjZjBkMB0GA1UdDgQWBBTh0YHlzlpfBKrS6badZrHF+qwshzAfBgNVHSMEGDAWgBTh0YHlzlpfBKrS6badZrHF+qwshzASBgNVHRMBAf8ECDAGAQH/AgEEMA4GA1UdDwEB/wQEAwIBhjANBgkqhkiG9w0BAQsFAAOCAgEAALIY1wkilt/urfEVM5vKzr6utOeDWCUczmWX/RX4ljpRdgF+5fAIS4vHtmXkqpSCOVeWUrJV9QvZn6L227ZwuE15cWi8DCDal3Ue90WgAJJZMfTshN4OI8cqW9E4EG9wglbEtMnObHlms8F3CHmrw3k6KmUkWGoa+/ENmcVl68u/cMRl1JbW2bM+/3A+SAg2c6iPDlehczKx2oa95QW0SkPPWGuNA/CE8CpyANIhu9XFrj3RQ3EqeRcSAQQod1RNuHpfETLU/A2gMmvn/w/sx7TB3W5BPs6rprOA37tutPq9u6FTZOcG1OqjC/B7yTqgI7rbyvox7DEXoX7rIiEqyNNUguTk/u3SZ4VXE2kmxdmSh3TQvybfbnXV4JbCZVaqiZraqc7oZMnRoWrXRG3ztbnbes/9qhRGI7PqXqeKJBztxRTEVj8ONs1dWN5szTwaPIvhkhO3CO5ErU2rVdUr89wKpNXbBODFKRtgxUT70YpmJ46VVaqdAhOZD9EUUn4YaeLaS8AjSF/h7UkjOibNc4qVDiPP+rkehFWM66PVnP1Msh93tc+taIfCEYVMxjh8zNbFuoc7fzvvrFILLe7ifvEIUqSVIC/AzplM/Jxw7buXFeGP1qVCBEHq391d/9RAfaZ12zkwFsl+IKwE/OZxW8AHa9i1p4GO0YSNuczzEm4=";

constexpr std::string_view kPermittedDnsNames[] = {
#include "brave/components/growser_ru_trust/ru_trusted_domains.inc"
};

std::set<std::string, std::less<>> ListedNames(
    const base::ListValue* extra_domains,
    const base::ListValue* withdrawn_domains) {
  std::set<std::string, std::less<>> names;
  for (std::string_view name : kPermittedDnsNames) {
    names.emplace(name);
  }
  // Union, not replacement - see the header.
  if (extra_domains) {
    for (const base::Value& value : *extra_domains) {
      if (!value.is_string() || value.GetString().empty()) {
        continue;
      }
      // growser#507: the network service drops the whole anchor over one name
      // that is not ASCII or is longer than 255 (IsValidDNSConstraint() in
      // profile_network_context_service.cc); such a name is dropped alone.
      if (!base::IsStringASCII(value.GetString()) ||
          value.GetString().size() > 255) {
        LOG(WARNING) << "ru-trust: update names an invalid DNS constraint, "
                        "dropped";
        continue;
      }
      // brave-core#127: a public suffix ("com", "co.uk", "github.io") would
      // extend the anchor to a whole zone; an update may name domains only.
      if (!net::registry_controlled_domains::HostHasRegistryControlledDomain(
              value.GetString(),
              net::registry_controlled_domains::INCLUDE_UNKNOWN_REGISTRIES,
              net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES)) {
        LOG(WARNING) << "ru-trust: update names a public suffix, dropped: "
                     << value.GetString();
        continue;
      }
      names.insert(value.GetString());
    }
  }
  // growser#452: a withdrawal is named and signed, and applies to both halves.
  if (withdrawn_domains) {
    for (const base::Value& value : *withdrawn_domains) {
      if (value.is_string()) {
        names.erase(value.GetString());
      }
    }
  }
  return names;
}

}  // namespace

base::ListValue GetTrustAnchorsPrefDefault(
    const base::ListValue* extra_domains,
    const base::ListValue* withdrawn_domains) {
  const std::set<std::string, std::less<>> names =
      ListedNames(extra_domains, withdrawn_domains);
  // growser#526: with no DNS subtree left, name constraints leave DNS names
  // unconstrained and the root would vouch for every domain.
  if (names.empty()) {
    return base::ListValue();
  }

  base::ListValue permitted_dns_names;
  permitted_dns_names.reserve(names.size());
  for (const std::string& name : names) {
    permitted_dns_names.Append(name);
  }

  base::DictValue constraints;
  constraints.Set("permitted_dns_names", std::move(permitted_dns_names));
  // brave-core#70: with no IP subtree present, name constraints permit every
  // IP address SAN. These two host ranges hold no routable address, so the
  // IP type is constrained and no IP address is permitted.
  constraints.Set("permitted_cidrs",
                  base::ListValue().Append("0.0.0.0/32").Append("::/128"));

  base::DictValue anchor;
  anchor.Set("certificate", kRussianTrustedRootCaBase64);
  anchor.Set("constraints", std::move(constraints));

  base::ListValue anchors;
  anchors.Append(std::move(anchor));
  return anchors;
}

base::ListValue GetTrustAnchorsPrefDefault(const PrefService* local_state) {
  // growser#508: the switch as this run found it, not as it is now;
  // growser#515: and not before a stale list has been refreshed.
  if (!local_state || !RuTrustUpdater::AnchorsActive()) {
    return base::ListValue();
  }
  return GetTrustAnchorsPrefDefault(
      &local_state->GetList(kRuTrustDomainsPref),
      &local_state->GetList(kRuTrustWithdrawnPref));
}

bool IsListedHost(std::string_view host,
                  const base::ListValue* extra_domains,
                  const base::ListValue* withdrawn_domains) {
  // A name constraint covers the name and every name under it.
  for (const std::string& name :
       ListedNames(extra_domains, withdrawn_domains)) {
    if (host == name || (host.size() > name.size() && host.ends_with(name) &&
                         host[host.size() - name.size() - 1] == '.')) {
      return true;
    }
  }
  return false;
}

}  // namespace growser_ru_trust
