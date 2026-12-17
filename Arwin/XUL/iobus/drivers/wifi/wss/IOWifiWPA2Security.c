/*
 * IOWifiWPA2Security.c
 *
 * WPA2 (RSN with PSK or 802.1X) advertisement recognizer.
 *
 * WPA3 is tested first by the aggregator so transition-mode networks are
 * identified as WPA3-capable when SAE/OWE and mandatory PMF are advertised.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>

#include "IOWifiSecurity.h"

bool
IOWifiWPA2SecurityMatch(const struct IOWifiSecurityAdvertisement *ad)
{
	if (ad == NULL || !ad->rsn_present)
		return (false);
	return (ad->rsn_psk || ad->rsn_8021x);
}
