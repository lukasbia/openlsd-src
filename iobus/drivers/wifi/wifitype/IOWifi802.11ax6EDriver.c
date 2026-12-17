/*
 * IOWifi802.11ax6EDriver.c
 *
 * IEEE 802.11ax (Wi-Fi 6E) 6 GHz PHY capability matcher.
 *
 * Wi-Fi 6E is 802.11ax operation in the 6 GHz band; 6 GHz support is
 * mandatory for this profile and is never inferred from generic HE support.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>

#include "IOWifiType.h"

bool
IOWifi80211ax6EMatch(const struct IOWifiPHYCapabilities *caps, uint32_t band)
{
	if (caps == NULL || band != IOWIFI_BAND_6GHZ)
		return (false);
	return ((caps->bands & IOWIFI_BAND_6GHZ) != 0 &&
	    (caps->phy_caps & IOWIFI_PHY_CAP_HE) != 0);
}
