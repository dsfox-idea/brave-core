/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

package org.chromium.chrome.browser.settings;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;
import static org.mockito.Mockito.mock;
import static org.mockito.Mockito.verify;

import android.content.Context;
import android.text.Spanned;
import android.text.style.ForegroundColorSpan;

import androidx.preference.Preference;
import androidx.test.core.app.ApplicationProvider;

import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.mockito.ArgumentCaptor;
import org.robolectric.annotation.Config;

import org.chromium.base.Callback;
import org.chromium.base.test.BaseRobolectricTestRunner;
import org.chromium.base.test.RobolectricUtil;
import org.chromium.chrome.R;
import org.chromium.chrome.browser.omaha.GrowserUpdates;
import org.chromium.chrome.browser.omaha.OmahaBase.UpdateStatus;
import org.chromium.chrome.browser.omaha.UpdateStatusProvider;
import org.chromium.chrome.browser.omaha.UpdateStatusProvider.UpdateState;
import org.chromium.components.browser_ui.settings.ChromeSwitchPreference;

import java.util.ArrayList;
import java.util.List;

/** brave-core#115: the updates rows in the main settings list. */
@RunWith(BaseRobolectricTestRunner.class)
@Config(manifest = Config.NONE)
public class GrowserUpdatesPreferenceControllerTest {
    /** Answers every check with "up to date" and counts them. */
    private static final class FakeOmaha implements GrowserUpdates.Omaha {
        int mChecks;

        @Override
        public int checkForUpdates() {
            mChecks++;
            return UpdateStatus.UPDATED;
        }

        @Override
        public void resumeSchedule() {}

        @Override
        public void refreshUpdateOffer() {}
    }

    private final FakeOmaha mOmaha = new FakeOmaha();
    private final List<Runnable> mAsked = new ArrayList<>();
    private final UpdateStatusProvider mUpdateStatus = mock(UpdateStatusProvider.class);
    private Context mContext;
    private ChromeSwitchPreference mUpdates;
    private Preference mCheckNow;

    @Before
    public void setUp() {
        mContext = ApplicationProvider.getApplicationContext();
        GrowserUpdates.setOmahaForTesting(mOmaha);
        GrowserUpdates.setEnabled(true);
        RobolectricUtil.runAllBackgroundAndUi();
        mOmaha.mChecks = 0;
        mUpdates = new ChromeSwitchPreference(mContext);
        mCheckNow = new Preference(mContext);
    }

    private void createController() {
        new GrowserUpdatesPreferenceController(
                mContext, mUpdates, mCheckNow, mAsked::add, mUpdateStatus);
    }

    /** What the update status tells its observers, as the app menu hears it. */
    @SuppressWarnings("unchecked")
    private void announce(@UpdateState int state) {
        ArgumentCaptor<Callback<UpdateStatusProvider.UpdateStatus>> observer =
                ArgumentCaptor.forClass(Callback.class);
        verify(mUpdateStatus).addObserver(observer.capture());
        UpdateStatusProvider.UpdateStatus status = new UpdateStatusProvider.UpdateStatus();
        status.updateState = state;
        observer.getValue().onResult(status);
    }

    private boolean isRed(CharSequence text) {
        if (!(text instanceof Spanned spanned)) return false;
        ForegroundColorSpan[] spans =
                spanned.getSpans(0, spanned.length(), ForegroundColorSpan.class);
        return spans.length == 1
                && spans[0].getForegroundColor()
                        == mContext.getColor(R.color.default_text_color_error);
    }

    @Test
    public void withUpdatesOnTheRowLooksLikeAnyOther() {
        createController();

        assertTrue(mUpdates.isChecked());
        assertFalse(isRed(mUpdates.getTitle()));
        assertNull(mUpdates.getSummary());
        assertFalse(mCheckNow.isVisible());
    }

    @Test
    public void cancelKeepsUpdatesOn() {
        createController();

        assertFalse(mUpdates.callChangeListener(false));

        assertEquals(1, mAsked.size());
        assertTrue(GrowserUpdates.isEnabled());
        assertTrue(mUpdates.isChecked());
        assertFalse(mCheckNow.isVisible());
    }

    @Test
    public void confirmingTurnsUpdatesOffAndPaintsTheRowRed() {
        createController();
        mUpdates.callChangeListener(false);

        mAsked.get(0).run();

        assertFalse(GrowserUpdates.isEnabled());
        assertFalse(mUpdates.isChecked());
        assertTrue(isRed(mUpdates.getTitle()));
        assertTrue(isRed(mUpdates.getSummary()));
        assertTrue(mCheckNow.isVisible());
    }

    @Test
    public void turningBackOnAsksNothing() {
        GrowserUpdates.setEnabled(false);
        createController();

        assertTrue(mUpdates.callChangeListener(true));

        assertTrue(mAsked.isEmpty());
        assertTrue(GrowserUpdates.isEnabled());
        assertFalse(isRed(mUpdates.getTitle()));
        assertFalse(mCheckNow.isVisible());
    }

    @Test
    public void checkNowRunsOneCheckAndSaysWhatItFound() {
        GrowserUpdates.setEnabled(false);
        createController();

        mCheckNow.getOnPreferenceClickListener().onPreferenceClick(mCheckNow);
        RobolectricUtil.runAllBackgroundAndUi();

        assertEquals(1, mOmaha.mChecks);
        assertEquals(
                mContext.getString(R.string.safety_check_updates_updated),
                String.valueOf(mCheckNow.getSummary()));
        assertFalse(GrowserUpdates.isEnabled());
        assertFalse(mUpdates.isChecked());
    }

    @Test
    public void aNewerVersionTurnsCheckNowIntoTheMenusUpdate() {
        GrowserUpdates.setEnabled(false);
        createController();

        announce(UpdateState.UPDATE_AVAILABLE);
        mCheckNow.getOnPreferenceClickListener().onPreferenceClick(mCheckNow);
        RobolectricUtil.runAllBackgroundAndUi();

        assertEquals(
                mContext.getString(R.string.menu_update), String.valueOf(mCheckNow.getTitle()));
        verify(mUpdateStatus).startIntentUpdate(mContext, false);
        assertEquals(0, mOmaha.mChecks);
        assertFalse(GrowserUpdates.isEnabled());
    }

    @Test
    public void anOfferThatGoesAwayGivesCheckNowBack() {
        GrowserUpdates.setEnabled(false);
        createController();

        announce(UpdateState.UPDATE_AVAILABLE);
        announce(UpdateState.NONE);

        assertEquals(
                mContext.getString(R.string.growser_updates_check_now),
                String.valueOf(mCheckNow.getTitle()));
    }
}
