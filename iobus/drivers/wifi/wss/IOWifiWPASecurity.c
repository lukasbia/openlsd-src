/*
 * IOWifiWPASecurity.c
 *
 * Legacy WPA (pre-RSN WPA1) advertisement recognizer.
 *
 * WPA is classified as insecure because it predates WPA2 and uses obsolete
 * cryptographic suites. The caller should warn and prefer WPA2 or WPA3.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>

#include "IOWifiSecurity.h"

bool
IOWifiWPASecurityMatch(const struct IOWifiSecurityAdvertisement *ad)
{
	return (ad != NULL && ad->wpa_present && !ad->rsn_present);
}
