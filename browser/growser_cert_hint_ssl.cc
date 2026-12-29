/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

#include "brave/browser/growser_cert_hint_ssl.h"

#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/task/thread_pool.h"
#include "brave/components/growser_cert_hint/cert_hint.h"
#include "brave/components/growser_ru_trust/ru_trust_anchors.h"
#include "brave/components/growser_ru_trust/ru_trust_updater.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/web_contents.h"
#include "net/cert/x509_certificate.h"
#include "net/ssl/ssl_info.h"
#include "url/gurl.h"

namespace growser {

void PrepareCertHint(content::WebContents* web_contents,
                     net::Error cert_error,
                     const net::SSLInfo& ssl_info,
                     const GURL& request_url,
                     base::OnceClosure done) {
  using growser_cert_hint::ChooseCertHint;
  if (cert_error != net::ERR_CERT_AUTHORITY_INVALID || !ssl_info.cert) {
    std::move(done).Run();
    return;
  }
  const std::string host(request_url.host());

  if (growser_cert_hint::IsRussianTrustedIssuer(*ssl_info.cert)) {
    PrefService* local_state = g_browser_process->local_state();
    const base::ListValue& domains =
        local_state->GetList(growser_ru_trust::kRuTrustDomainsPref);
    const base::ListValue& withdrawn =
        local_state->GetList(growser_ru_trust::kRuTrustWithdrawnPref);
    const bool listed =
        growser_ru_trust::IsListedHost(host, &domains, &withdrawn);
    // growser#508: what this run trusts; a switch turned on since still
    // needs the restart the hint names. growser#525: switched on, the run
    // may still wait for a fresh list - unless it was switched off since,
    // and then the list will not turn it on.
    using growser_cert_hint::RuTrustState;
    using growser_ru_trust::RuTrustUpdater;
    const bool on_now =
        local_state->GetBoolean(growser_ru_trust::kRuTrustEnabledPref);
    const RuTrustState ru_trust =
        !RuTrustUpdater::EnabledAtStartup() ? RuTrustState::kOff
        : RuTrustUpdater::AnchorsActive()   ? RuTrustState::kActive
        : on_now                            ? RuTrustState::kWaiting
                                            : RuTrustState::kOff;
    if (!listed || ru_trust == RuTrustState::kActive) {
      growser_cert_hint::SetCertHint(
          host, *ssl_info.cert,
          ChooseCertHint(/*russian_issuer=*/true, listed, ru_trust,
                         /*setting_would_trust=*/false));
      std::move(done).Run();
      return;
    }
    // growser#507: the issuer's name is only a name. The switch is named
    // only if the chain verifies against the root it would trust, under the
    // constraints it would carry.
    scoped_refptr<net::X509Certificate> chain =
        ssl_info.unverified_cert ? ssl_info.unverified_cert : ssl_info.cert;
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_BLOCKING},
        base::BindOnce(&growser_cert_hint::AnchorsWouldTrust, std::move(chain),
                       host,
                       growser_ru_trust::GetTrustAnchorsPrefDefault(
                           &domains, &withdrawn)),
        base::BindOnce(
            [](scoped_refptr<net::X509Certificate> cert, std::string host,
               RuTrustState ru_trust, base::OnceClosure done,
               bool anchors_trust) {
              growser_cert_hint::SetCertHint(
                  host, *cert,
                  ChooseCertHint(/*russian_issuer=*/true,
                                 /*ru_trust_listed=*/true, ru_trust,
                                 anchors_trust));
              std::move(done).Run();
            },
            ssl_info.cert, host, ru_trust, std::move(done)));
    return;
  }

  // With the system's roots already trusted they did not help either, and a
  // setting the policy holds is not the user's to turn on.
  const PrefService* profile_prefs =
      Profile::FromBrowserContext(web_contents->GetBrowserContext())
          ->GetPrefs();
  if (profile_prefs->GetBoolean(prefs::kCAPlatformIntegrationEnabled) ||
      !profile_prefs->IsUserModifiablePreference(
          prefs::kCAPlatformIntegrationEnabled)) {
    growser_cert_hint::SetCertHint(host, *ssl_info.cert,
                                   growser_cert_hint::CertHint::kNone);
    std::move(done).Run();
    return;
  }

  // The chain as the server sent it; |cert| is what verification built.
  scoped_refptr<net::X509Certificate> chain =
      ssl_info.unverified_cert ? ssl_info.unverified_cert : ssl_info.cert;
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_BLOCKING},
      base::BindOnce(&growser_cert_hint::SystemStoreWouldTrust,
                     std::move(chain), host),
      base::BindOnce(
          [](scoped_refptr<net::X509Certificate> cert, std::string host,
             base::OnceClosure done, bool system_store_trusts) {
            growser_cert_hint::SetCertHint(
                host, *cert,
                ChooseCertHint(/*russian_issuer=*/false,
                               /*ru_trust_listed=*/false,
                               growser_cert_hint::RuTrustState::kOff,
                               system_store_trusts));
            std::move(done).Run();
          },
          ssl_info.cert, host, std::move(done)));
}

}  // namespace growser
