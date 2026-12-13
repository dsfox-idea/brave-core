/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

package org.chromium.chrome.browser.settings;

import android.content.Context;
import android.text.SpannableString;
import android.text.Spanned;
import android.text.style.ForegroundColorSpan;

import androidx.appcompat.app.AlertDialog;
import androidx.preference.Preference;
import androidx.preference.PreferenceFragmentCompat;

import org.chromium.base.ApkInfo;
import org.chromium.base.Callback;
import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;
import org.chromium.chrome.R;
import org.chromium.chrome.browser.omaha.GrowserUpdates;
import org.chromium.chrome.browser.omaha.OmahaBase.UpdateStatus;
import org.chromium.chrome.browser.omaha.UpdateStatusProvider;
import org.chromium.chrome.browser.omaha.UpdateStatusProvider.UpdateState;
import org.chromium.components.browser_ui.settings.ChromeSwitchPreference;

/**
 * The browser updates rows in the main settings list (brave-core#115): a switch that asks before
 * it turns updates off and is red while they are off, and a "Check now" row shown only then. When
 * a check finds a newer version, that row offers it the way the app menu does.
 */
@NullMarked
public class GrowserUpdatesPreferenceController {
    public static final String PREF_UPDATES = "growser_updates";
    public static final String PREF_CHECK_NOW = "growser_updates_check_now";

    /** Asks the user before updates go off; runs {@code onConfirmed} only on "Turn off". */
    public interface Confirmation {
        void ask(Runnable onConfirmed);
    }

    private final Context mContext;
    private final ChromeSwitchPreference mSwitch;
    private final Preference mCheckNow;
    private final Confirmation mConfirmation;
    private final UpdateStatusProvider mUpdateStatus;
    private final Callback<UpdateStatusProvider.UpdateStatus> mStatusObserver = this::onStatus;
    private boolean mUpdateAvailable;
    private @Nullable String mLastCheckResult;

    public static @Nullable GrowserUpdatesPreferenceController maybeCreate(
            PreferenceFragmentCompat fragment) {
        ChromeSwitchPreference updates = fragment.findPreference(PREF_UPDATES);
        Preference checkNow = fragment.findPreference(PREF_CHECK_NOW);
        if (updates == null || checkNow == null) return null;
        Context context = fragment.requireContext();
        return new GrowserUpdatesPreferenceController(
                context,
                updates,
                checkNow,
                onConfirmed -> confirm(context, onConfirmed),
                UpdateStatusProvider.getInstance());
    }

    GrowserUpdatesPreferenceController(
            Context context,
            ChromeSwitchPreference updates,
            Preference checkNow,
            Confirmation confirmation,
            UpdateStatusProvider updateStatus) {
        mContext = context;
        mSwitch = updates;
        mCheckNow = checkNow;
        mConfirmation = confirmation;
        mUpdateStatus = updateStatus;

        mSwitch.setChecked(GrowserUpdates.isEnabled());
        mSwitch.setOnPreferenceChangeListener(
                (preference, newValue) -> onSwitchChanged((boolean) newValue));
        mCheckNow.setOnPreferenceClickListener(preference -> onCheckNowClicked());
        mUpdateStatus.addObserver(mStatusObserver);
        render();
    }

    public void destroy() {
        mUpdateStatus.removeObserver(mStatusObserver);
    }

    private boolean onSwitchChanged(boolean enabled) {
        if (enabled) {
            GrowserUpdates.setEnabled(true);
            mLastCheckResult = null;
            render();
            return true;
        }
        mConfirmation.ask(
                () -> {
                    GrowserUpdates.setEnabled(false);
                    mSwitch.setChecked(false);
                    render();
                });
        // The switch moves only once the user confirms.
        return false;
    }

    private boolean onCheckNowClicked() {
        if (mUpdateAvailable) {
            mUpdateStatus.startIntentUpdate(mContext, false);
            return true;
        }
        mCheckNow.setEnabled(false);
        GrowserUpdates.checkNow(
                status -> {
                    mCheckNow.setEnabled(true);
                    mLastCheckResult = describe(status);
                    render();
                });
        return true;
    }

    private void onStatus(UpdateStatusProvider.UpdateStatus status) {
        mUpdateAvailable = status.updateState == UpdateState.UPDATE_AVAILABLE;
        render();
    }

    private @Nullable String describe(@UpdateStatus int status) {
        switch (status) {
            case UpdateStatus.UPDATED:
                return mContext.getString(R.string.safety_check_updates_updated);
            case UpdateStatus.OFFLINE:
                return mContext.getString(R.string.safety_check_updates_offline);
            case UpdateStatus.FAILED:
                return mContext.getString(R.string.safety_check_updates_error);
            default:
                // A newer version is offered through the update status.
                return null;
        }
    }

    private void render() {
        String title = mContext.getString(R.string.growser_updates_title);
        // Preference.setTitle compares text only and would drop a change of colour alone.
        mSwitch.setTitle(null);
        if (GrowserUpdates.isEnabled()) {
            mSwitch.setTitle(title);
            mSwitch.setSummary(null);
            mCheckNow.setVisible(false);
            return;
        }

        int red = mContext.getColor(R.color.default_text_color_error);
        mSwitch.setTitle(colored(title, red));
        mSwitch.setSummary(
                colored(
                        mContext.getString(
                                R.string.growser_updates_off_status,
                                ApkInfo.getPackageVersionName()),
                        red));
        mCheckNow.setVisible(true);
        if (mUpdateAvailable) {
            mCheckNow.setTitle(R.string.menu_update);
            mCheckNow.setSummary(R.string.menu_update_summary_default);
        } else {
            mCheckNow.setTitle(R.string.growser_updates_check_now);
            mCheckNow.setSummary(mLastCheckResult);
        }
    }

    private static CharSequence colored(String text, int color) {
        SpannableString spannable = new SpannableString(text);
        spannable.setSpan(
                new ForegroundColorSpan(color), 0, text.length(), Spanned.SPAN_INCLUSIVE_EXCLUSIVE);
        return spannable;
    }

    private static void confirm(Context context, Runnable onConfirmed) {
        new AlertDialog.Builder(context, R.style.ThemeOverlay_BrowserUI_AlertDialog)
                .setMessage(R.string.growser_updates_confirm_body)
                .setPositiveButton(
                        R.string.growser_updates_confirm_turn_off,
                        (dialog, which) -> onConfirmed.run())
                .setNegativeButton(R.string.cancel, null)
                .show();
    }
}
