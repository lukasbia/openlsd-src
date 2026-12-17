/*
 * IOWifiWPA3Security.c
 *
 * WPA3/SAE and WPA3-Enterprise advertisement recognizer.
 *
 * WPA3 requires RSN information and protected management frames. SAE and OWE
 * are the recognized personal/enhanced-open AKM indicators here.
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
	if (ad == NULL || !ad->rsn_present || !ad->pmf_capable ||
	    !ad->pmf_required)
		return (false);
	return (ad->sae || ad->wpa3_8021x);
}
