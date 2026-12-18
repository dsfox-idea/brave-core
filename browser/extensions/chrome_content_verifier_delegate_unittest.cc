/* Copyright (c) 2021 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "chrome/browser/extensions/chrome_content_verifier_delegate.h"

#include "base/metrics/field_trial.h"
#include "base/test/scoped_command_line.h"
#include "base/test/scoped_feature_list.h"
#include "build/build_config.h"
#include "chrome/common/chrome_switches.h"
#include "testing/gtest/include/gtest/gtest.h"

#if BUILDFLAG(IS_MAC) || defined(OFFICIAL_BUILD)

TEST(ChromeContentVerifierDelegateUnitTest, TestShouldEnforce) {
  EXPECT_EQ(extensions::ChromeContentVerifierDelegate::GetDefaultMode(),
            extensions::ChromeContentVerifierDelegate::VerifyInfo::Mode::
                ENFORCE_STRICT);
}

#else

TEST(ChromeContentVerifierDelegateUnitTest, TestShouldNotEnforce) {
  EXPECT_EQ(extensions::ChromeContentVerifierDelegate::GetDefaultMode(),
            extensions::ChromeContentVerifierDelegate::VerifyInfo::Mode::NONE);
}

#endif  // BUILDFLAG(IS_MAC) || defined(OFFICIAL_BUILD)

#if BUILDFLAG(IS_MAC)
TEST(ChromeContentVerifierDelegateUnitTest, RejectsVerificationDowngrade) {
  using Delegate = extensions::ChromeContentVerifierDelegate;
  base::test::ScopedFeatureList features;
  features.InitWithEmptyFeatureAndFieldTrialLists();
  ASSERT_TRUE(base::FieldTrialList::CreateFieldTrial(
      "ExtensionContentVerification", "None"));
  base::test::ScopedCommandLine command;
  command.GetProcessCommandLine()->AppendSwitchASCII(
      switches::kExtensionContentVerification,
      switches::kExtensionContentVerificationBootstrap);
  EXPECT_EQ(Delegate::GetDefaultMode(),
            Delegate::VerifyInfo::Mode::ENFORCE_STRICT);
}
#endif  // BUILDFLAG(IS_MAC)
