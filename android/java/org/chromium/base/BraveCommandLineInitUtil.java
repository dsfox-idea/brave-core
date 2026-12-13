/* Copyright (c) 2020 The Brave Authors. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

package org.chromium.base;

import android.annotation.SuppressLint;
import android.content.SharedPreferences;

import androidx.annotation.Nullable;
import androidx.annotation.VisibleForTesting;

import org.chromium.build.annotations.NullMarked;
import org.chromium.chrome.browser.BraveConfig; // Growser-gh123

import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.io.IOException;
import java.util.function.Supplier;

@NullMarked
public abstract class BraveCommandLineInitUtil {
    private static final String TAG = "BraveCommandLineInitUtil";

    // Duplicate constant to avoid pull dependency into base
    private static final String PREF_QA_VLOG_REWARDS = "qa_vlog_rewards";
    private static final String PREF_QA_COMMAND_LINE = "qa_command_line";
    private static final String PREF_LINK_SUBSCRIPTION_ON_STAGING = "link_subscription_on_staging";
    private static final String TEST_VARIATIONS_SERVER_URL_FILE =
            "/data/local/tmp/brave-test-variations-server-url";
    private static final String TEST_DAY_ZERO_EXPT_FILE =
            "/data/local/tmp/brave-test-day-zero-expt";
    // Growser-gh123
    private static final String SWITCH_ACCEPT_EMPTY_SEED_SIGNATURE =
            "accept-empty-variations-seed-signature";

    // Growser-gh123: release builds ignore the test hooks below.
    @VisibleForTesting static boolean sOfficialBuild = BraveConfig.OFFICIAL_BUILD;

    public static void initCommandLine(
            String fileName, @Nullable Supplier<Boolean> shouldUseDebugFlags) {
        CommandLineInitUtil.initCommandLine(fileName, shouldUseDebugFlags);
        appendBraveSwitchesAndArguments();
    }

    // Suppress to access SharedPreferences, which is discouraged; we cannot depend on //chrome from
    // //base to use ChromeSharedPreferences
    @VisibleForTesting
    @SuppressWarnings("UseSharedPreferencesManagerFromChromeCheck")
    static void appendBraveSwitchesAndArguments() {
        SharedPreferences sharedPreferences = ContextUtils.getAppSharedPreferences();
        String qaCommandLine = sharedPreferences.getString(PREF_QA_COMMAND_LINE, "");
        if (sharedPreferences.getBoolean(PREF_QA_VLOG_REWARDS, false)) {
            qaCommandLine += " --enable-logging=stderr";
            qaCommandLine +=
                    " --vmodule=*/brave_ads/*=6,*/brave_user_model/*=6,*/bat_ads/*=6,*/brave_rewards/*=6,*/brave_adaptive_captcha/*=6"; // presubmit: ignore-long-line
        }

        // For testing we need custom variations server url prior to the first time run, so we try
        // to read it from the file.
        File variationsServerFile = new File(TEST_VARIATIONS_SERVER_URL_FILE);
        if (!sOfficialBuild && variationsServerFile.exists()) { // Growser-gh123
            try (BufferedReader reader = new BufferedReader(new FileReader(variationsServerFile))) {
                String testVariationsServerUrl = reader.readLine();
                if (testVariationsServerUrl != null && !testVariationsServerUrl.isEmpty()) {
                    Log.w(TAG,
                            "New test variations server url applied: " + testVariationsServerUrl);
                    qaCommandLine += " --variations-server-url=" + testVariationsServerUrl;
                } else {
                    Log.w(TAG, "Variations server file appears to be empty");
                }
            } catch (IOException e) {
                Log.e(TAG, "Failed to read variations server file: " + e.getMessage());
            }
        }

        File dayZeroExptFile = new File(TEST_DAY_ZERO_EXPT_FILE);
        if (!sOfficialBuild && dayZeroExptFile.exists()) { // Growser-gh123
            try (BufferedReader reader = new BufferedReader(new FileReader(dayZeroExptFile))) {
                String testDayZeroExpt = reader.readLine();
                if (testDayZeroExpt != null && !testDayZeroExpt.isEmpty()) {
                    Log.w(TAG, "Day zero expt applied: " + testDayZeroExpt);
                    qaCommandLine += testDayZeroExpt;
                } else {
                    Log.w(TAG, "Day zero expt file appears to be empty");
                }
            } catch (IOException e) {
                Log.e(TAG, "Failed to read Day zero expt file: " + e.getMessage());
            }
        }

        if (sharedPreferences.getBoolean(PREF_LINK_SUBSCRIPTION_ON_STAGING, false)) {
            qaCommandLine +=
                    " --env-leo=staging --env-ai-chat.bsg=dev --env-ai-chat-premium.bsg=dev";
        }

        @SuppressLint("VisibleForTests")
        String[] args = CommandLine.tokenizeQuotedArguments(qaCommandLine.toCharArray());
        CommandLine.getInstance().appendSwitchesAndArguments(args);

        // In cr150, CreateFeatureList() (and thus VerifyAndParseSeedImpl) is now called
        // from Java via InitializeFeatureList.initializeFeatureList() before
        // BraveMainDelegate::BasicStartupComplete() runs AppendBraveCommandLineOptions.
        // If --variations-pr= is set, the PR test seed has no signature, so we must
        // add accept-empty-variations-seed-signature here — before any native code
        // touches the seed — otherwise signature verification wipes the stored seed.
        // Growser-gh123: a release build takes no unsigned seed, whoever asked
        // for one - Chromium honors the switch in any build.
        if (sOfficialBuild) {
            CommandLine.getInstance().removeSwitch(SWITCH_ACCEPT_EMPTY_SEED_SIGNATURE);
        } else if (CommandLine.getInstance().hasSwitch("variations-pr")) {
            CommandLine.getInstance().appendSwitch(SWITCH_ACCEPT_EMPTY_SEED_SIGNATURE);
        }
    }
}
