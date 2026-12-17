/*
 * IOWifiWEPSecurity.c
 *
 * Legacy WEP advertisement recognizer.
 *
 * A privacy-capable BSS with neither RSN nor WPA information is classified
 * as WEP for compatibility with legacy 802.11 networks. WEP is insecure.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>

#include "IOWifiSecurity.h"

bool
IOWifiWEPSecurityMatch(const struct IOWifiSecurityAdvertisement *ad)
{
	return (ad != NULL && ad->privacy && !ad->rsn_present &&
	    !ad->wpa_present);
}
