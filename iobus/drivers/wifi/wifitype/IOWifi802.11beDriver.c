/*
 * IOWifi802.11beDriver.c
 *
 * IEEE 802.11be (Wi-Fi 7) PHY capability matcher.
 *
 * EHT can operate in the 2.4, 5, and 6 GHz bands. This profile classifies
 * advertised EHT capability; it does not replace a chipset's EHT MAC/PHY
 * implementation or imply that a particular radio is supported.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>

#include "IOWifiType.h"

bool
IOWifi80211beMatch(const struct IOWifiPHYCapabilities *caps, uint32_t band)
{
	if (caps == NULL || (band & (IOWIFI_BAND_2GHZ | IOWIFI_BAND_5GHZ |
	    IOWIFI_BAND_6GHZ)) == 0 || (band & (band - 1)) != 0)
		return (false);
	if ((caps->bands & band) == 0)
		return (false);
	return ((caps->phy_caps & IOWIFI_PHY_CAP_EHT) != 0);
}
