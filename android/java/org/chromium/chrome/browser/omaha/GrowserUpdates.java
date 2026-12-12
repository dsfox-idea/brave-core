/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

package org.chromium.chrome.browser.omaha;

import android.content.SharedPreferences;

import org.chromium.base.Callback;
import org.chromium.base.ResettersForTesting;
import org.chromium.base.task.PostTask;
import org.chromium.base.task.TaskTraits;
import org.chromium.build.annotations.NullMarked;
import org.chromium.chrome.browser.omaha.OmahaBase.UpdateStatus;

/**
 * The browser updates setting (brave-core#115), one per installation and on by default. While it
 * is off nothing checks on its own: OmahaBase.isDisabled() reads the same preference. "Check now"
 * runs one check whatever the setting says.
 */
@NullMarked
public final class GrowserUpdates {
    /** What the setting asks of Omaha. */
    public interface Omaha {
        /** Runs one update check; called on a background thread. */
        @UpdateStatus
        int checkForUpdates();

        /** Starts the schedule again after updates were off. */
        void resumeSchedule();

        /** Makes the update offer read what Omaha last stored. */
        void refreshUpdateOffer();
    }

    private static final Omaha REAL_OMAHA =
            new Omaha() {
                @Override
                public int checkForUpdates() {
                    return OmahaService.getInstance().checkForUpdates();
                }

                @Override
                public void resumeSchedule() {
                    OmahaBase.onForegroundSessionStart();
                }

                @Override
                public void refreshUpdateOffer() {
                    UpdateStatusProvider.getInstance().recheck();
                }
            };

    private static Omaha sOmaha = REAL_OMAHA;

    private GrowserUpdates() {}

    public static void setOmahaForTesting(Omaha omaha) {
        sOmaha = omaha;
        ResettersForTesting.register(() -> sOmaha = REAL_OMAHA);
    }

    public static boolean isEnabled() {
        return OmahaPrefUtils.getSharedPreferences()
                .getBoolean(OmahaBase.PREF_GROWSER_UPDATES_ENABLED, true);
    }

    /**
     * Turning off forgets an update an earlier check found, so nothing keeps offering it. Turning
     * on resumes the schedule and checks once.
     */
    public static void setEnabled(boolean enabled) {
        OmahaPrefUtils.getSharedPreferences()
                .edit()
                .putBoolean(OmahaBase.PREF_GROWSER_UPDATES_ENABLED, enabled)
                .apply();
        if (!enabled) {
            forgetFoundUpdate();
            return;
        }
        sOmaha.resumeSchedule();
        // The check can outlive the setting: if updates went off again while it ran, what it
        // stored is not an offer.
        checkNow(
                status -> {
                    if (!isEnabled()) forgetFoundUpdate();
                });
    }

    private static void forgetFoundUpdate() {
        SharedPreferences.Editor editor = OmahaPrefUtils.getSharedPreferences().edit();
        OmahaBase.setVersionConfig(editor, null);
        editor.apply();
        sOmaha.refreshUpdateOffer();
    }

    /** Runs one check and reports its {@link UpdateStatus} on the UI thread. */
    public static void checkNow(Callback<Integer> done) {
        PostTask.postTask(
                TaskTraits.USER_VISIBLE,
                () -> {
                    @UpdateStatus int status = sOmaha.checkForUpdates();
                    PostTask.postTask(
                            TaskTraits.UI_DEFAULT,
                            () -> {
                                sOmaha.refreshUpdateOffer();
                                done.onResult(status);
                            });
                });
    }
}
