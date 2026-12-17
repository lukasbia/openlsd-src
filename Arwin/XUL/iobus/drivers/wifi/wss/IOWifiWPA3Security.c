/*
 * IOWifiWPA3Security.c
 *
 * WPA3/SAE and WPA3-Enterprise advertisement recognizer.
 *
 * WPA3 requires RSN information, PMF capability, and SAE/FT-SAE or a
 * WPA3-Enterprise Suite-B AKM. Transition-mode APs may set MFPC without MFPR.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>

#include "IOWifiSecurity.h"

bool
IOWifiWPA3SecurityMatch(const struct IOWifiSecurityAdvertisement *ad)
{
	if (ad == NULL || !ad->rsn_present || !ad->pmf_capable)
		return (false);
	return (ad->sae || ad->wpa3_8021x);
}
