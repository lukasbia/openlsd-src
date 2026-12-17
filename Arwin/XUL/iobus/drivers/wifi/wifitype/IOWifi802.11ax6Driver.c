/*
 * IOWifi802.11ax6Driver.c
 *
 * IEEE 802.11ax (Wi-Fi 6) 2.4/5 GHz PHY capability matcher.
 *
 * This profile deliberately excludes 6 GHz, which is classified by the
 * distinct Wi-Fi 6E profile.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>

#include "IOWifiType.h"

bool
IOWifi80211ax6Match(const struct IOWifiPHYCapabilities *caps, uint32_t band)
{
	if (caps == NULL || (band != IOWIFI_BAND_2GHZ &&
	    band != IOWIFI_BAND_5GHZ))
		return (false);
	return ((caps->bands & band) != 0 &&
	    (caps->phy_caps & IOWIFI_PHY_CAP_HE) != 0);
}
