/*
 * IOWifi802.11acDriver.c
 *
 * IEEE 802.11ac (Wi-Fi 5) and pre-HE legacy PHY capability matcher.
 *
 * Selects VHT operation on 5 GHz, or HT/legacy a/b/g operation on 2.4/5 GHz,
 * only when HE/EHT is not advertised. It is a compatibility profile, not a
 * separate chipset hardware driver.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>

#include "IOWifiType.h"

bool
IOWifi80211acMatch(const struct IOWifiPHYCapabilities *caps, uint32_t band)
{
	uint32_t older_caps;

	if (caps == NULL || (band != IOWIFI_BAND_2GHZ &&
	    band != IOWIFI_BAND_5GHZ) || (caps->bands & band) == 0)
		return (false);
	if ((caps->phy_caps & (IOWIFI_PHY_CAP_HE | IOWIFI_PHY_CAP_EHT)) != 0)
		return (false);

	older_caps = IOWIFI_PHY_CAP_VHT | IOWIFI_PHY_CAP_HT |
	    IOWIFI_PHY_CAP_OFDM | IOWIFI_PHY_CAP_DSSS;
	if ((caps->phy_caps & IOWIFI_PHY_CAP_VHT) != 0)
		return (band == IOWIFI_BAND_5GHZ);
	return ((caps->phy_caps & older_caps) != 0);
}
