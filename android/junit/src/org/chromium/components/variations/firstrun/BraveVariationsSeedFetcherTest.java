/* Copyright (c) 2026 Dmitry Golubnichiy. All rights reserved.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at https://mozilla.org/MPL/2.0/. */

package org.chromium.components.variations.firstrun;

import static org.junit.Assert.assertEquals;

import org.junit.Test;
import org.junit.runner.RunWith;

import org.chromium.base.test.BaseRobolectricTestRunner;
import org.chromium.base.test.util.CommandLineFlags;
import org.chromium.components.variations.VariationsSwitches;

import java.net.HttpURLConnection;

/** brave-core#37: the seed request must not carry the device model. */
@RunWith(BaseRobolectricTestRunner.class)
@CommandLineFlags.Add(
        VariationsSwitches.VARIATIONS_SERVER_URL + "=https://backend.growser.org/seed")
public class BraveVariationsSeedFetcherTest {
    @Test
    public void testTheSeedRequestNamesNeitherTheOsNorTheDevice() throws Exception {
        HttpURLConnection connection =
                new BraveVariationsSeedFetcher()
                        .getServerConnection(
                                VariationsSeedFetcher.SeedFetchParameters.Builder.newBuilder()
                                        .setPlatform(
                                                VariationsSeedFetcher.VariationsPlatform.ANDROID)
                                        .setMilestone("159")
                                        .setChannel("stable")
                                        .build());
        assertEquals(
                "https://backend.growser.org/seed?osname=android&milestone=159&channel=stable",
                connection.getURL().toString());
        assertEquals("Growser", connection.getRequestProperty("User-Agent"));
    }
}
