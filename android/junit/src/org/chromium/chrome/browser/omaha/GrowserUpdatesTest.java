/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

package org.chromium.chrome.browser.omaha;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.content.SharedPreferences;

import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.annotation.Config;

import org.chromium.base.Callback;
import org.chromium.base.CommandLine;
import org.chromium.base.ThreadUtils;
import org.chromium.base.test.BaseRobolectricTestRunner;
import org.chromium.base.test.RobolectricUtil;
import org.chromium.chrome.browser.omaha.OmahaBase.UpdateStatus;
import org.chromium.chrome.browser.omaha.OmahaBase.VersionConfig;
import org.chromium.chrome.browser.omaha.UpdateStatusProvider.UpdateState;

import java.util.ArrayList;
import java.util.List;

/** brave-core#115: the browser updates setting on Android. */
@RunWith(BaseRobolectricTestRunner.class)
@Config(manifest = Config.NONE)
public class GrowserUpdatesTest {
    private static final String NEWER = "999.0.0.0";
    private static final String APK = "https://growser.org/android/Growser.apk";
    private static final String UPDATE_TYPE_SWITCH = "force-update-menu-type";
    private static final String MARKET_URL_SWITCH = "market-url-for-testing";

    /** Counts what the setting asks of Omaha; a check keeps what it found, as Omaha's does. */
    private static final class FakeOmaha implements GrowserUpdates.Omaha {
        int mChecks;
        int mResumes;
        int mRefreshes;

        @Override
        public int checkForUpdates() {
            mChecks++;
            prefs().edit()
                    .putString(OmahaPrefUtils.PREF_LATEST_VERSION, NEWER)
                    .putString(OmahaPrefUtils.PREF_MARKET_URL, APK)
                    .commit();
            return UpdateStatus.OUTDATED;
        }

        @Override
        public void resumeSchedule() {
            mResumes++;
        }

        @Override
        public void refreshUpdateOffer() {
            mRefreshes++;
        }
    }

    private static final class TestDelegate extends OmahaDelegate {
        @Override
        boolean isInSystemImage() {
            return false;
        }

        @Override
        ExponentialBackoffScheduler getScheduler() {
            return new ExponentialBackoffScheduler("growser-updates-test", 1000, 1000);
        }

        @Override
        String generateUUID() {
            return "uuid";
        }

        @Override
        boolean isChromeBeingUsed() {
            return true;
        }

        @Override
        void scheduleService(long currentTimestampMs, long nextTimestampMs) {}

        @Override
        RequestGenerator createRequestGenerator() {
            return new GrowserRequestGenerator();
        }
    }

    /** The real OmahaBase, answering every request with a newer version and counting them. */
    private static final class CountingOmahaBase extends OmahaBase {
        int mRequests;

        CountingOmahaBase() {
            super(new TestDelegate());
        }

        @Override
        protected String getInstalledVersion() {
            return "159.26.1212.0";
        }

        @Override
        protected VersionConfig generateAndPostRequest(
                long currentTimestamp,
                String sessionID,
                RequestData currentRequest,
                long timestampOfInstall) {
            mRequests++;
            return new VersionConfig(NEWER, APK, 7235, "ok");
        }
    }

    private final FakeOmaha mOmaha = new FakeOmaha();

    @Before
    public void setUp() {
        prefs().edit().clear().commit();
        GrowserUpdates.setOmahaForTesting(mOmaha);
    }

    private static SharedPreferences prefs() {
        return OmahaPrefUtils.getSharedPreferences();
    }

    @Test
    public void updatesAreOnByDefault() {
        assertTrue(GrowserUpdates.isEnabled());
        assertFalse(OmahaBase.isDisabled());
    }

    @Test
    public void withUpdatesOffOmahaSendsNothingOnItsOwn() {
        GrowserUpdates.setEnabled(false);
        CountingOmahaBase omaha = new CountingOmahaBase();

        omaha.run();

        assertTrue(OmahaBase.isDisabled());
        assertEquals(0, omaha.mRequests);
    }

    @Test
    public void checkNowSendsOneRequestWhileOffAndKeepsWhatItFound() {
        GrowserUpdates.setEnabled(false);
        CountingOmahaBase omaha = new CountingOmahaBase();

        ThreadUtils.hasSubtleSideEffectsSetThreadAssertsDisabledForTesting(true);
        assertEquals(UpdateStatus.OUTDATED, omaha.checkForUpdates());

        assertEquals(1, omaha.mRequests);
        assertEquals(NEWER, prefs().getString(OmahaPrefUtils.PREF_LATEST_VERSION, ""));
        assertEquals(APK, prefs().getString(OmahaPrefUtils.PREF_MARKET_URL, ""));
        assertFalse(GrowserUpdates.isEnabled());
    }

    @Test
    public void checkNowRunsOneCheckAndRefreshesTheOffer() {
        GrowserUpdates.setEnabled(false);
        List<Integer> results = new ArrayList<>();

        GrowserUpdates.checkNow(results::add);
        RobolectricUtil.runAllBackgroundAndUi();

        assertEquals(1, mOmaha.mChecks);
        assertEquals(List.of(UpdateStatus.OUTDATED), results);
        // One refresh when updates went off, one after the check.
        assertEquals(2, mOmaha.mRefreshes);
        assertFalse(GrowserUpdates.isEnabled());
    }

    @Test
    public void turningOffForgetsAnUpdateFoundEarlier() {
        prefs().edit()
                .putString(OmahaPrefUtils.PREF_LATEST_VERSION, NEWER)
                .putString(OmahaPrefUtils.PREF_MARKET_URL, APK)
                .commit();

        GrowserUpdates.setEnabled(false);

        assertEquals("", prefs().getString(OmahaPrefUtils.PREF_LATEST_VERSION, NEWER));
        assertEquals("", prefs().getString(OmahaPrefUtils.PREF_MARKET_URL, APK));
        assertEquals(1, mOmaha.mRefreshes);
        assertEquals(0, mOmaha.mChecks);
    }

    @Test
    public void turningBackOnResumesTheScheduleAndChecksOnce() {
        GrowserUpdates.setEnabled(false);

        GrowserUpdates.setEnabled(true);
        RobolectricUtil.runAllBackgroundAndUi();

        assertFalse(OmahaBase.isDisabled());
        assertEquals(1, mOmaha.mResumes);
        assertEquals(1, mOmaha.mChecks);
    }

    @Test
    public void anUpdateFoundAfterUpdatesWentOffAgainIsNotOffered() {
        GrowserUpdates.setEnabled(false);
        GrowserUpdates.setEnabled(true);

        // Off again while the check that turning on started is still running.
        GrowserUpdates.setEnabled(false);
        RobolectricUtil.runAllBackgroundAndUi();

        assertEquals(1, mOmaha.mChecks);
        assertEquals("", prefs().getString(OmahaPrefUtils.PREF_LATEST_VERSION, NEWER));
        assertEquals("", prefs().getString(OmahaPrefUtils.PREF_MARKET_URL, APK));
    }

    @Test
    public void recheckTellsObserversTheStatusAgain() {
        CommandLine.getInstance().appendSwitchWithValue(UPDATE_TYPE_SWITCH, "update_available");
        // Given here, the URL is not looked up in variations, which need native code.
        CommandLine.getInstance().appendSwitchWithValue(MARKET_URL_SWITCH, APK);
        List<Integer> states = new ArrayList<>();
        Callback<UpdateStatusProvider.UpdateStatus> observer =
                status -> states.add(status.updateState);
        UpdateStatusProvider provider = UpdateStatusProvider.getInstance();
        provider.addObserver(observer);
        RobolectricUtil.runAllBackgroundAndUi();

        CommandLine.getInstance().appendSwitchWithValue(UPDATE_TYPE_SWITCH, "none");
        provider.recheck();
        RobolectricUtil.runAllBackgroundAndUi();
        provider.removeObserver(observer);

        assertEquals(List.of(UpdateState.UPDATE_AVAILABLE, UpdateState.NONE), states);
    }
}
