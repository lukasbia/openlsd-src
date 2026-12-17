/*
 * IOWifiSecurity.c
 *
 * Ordered Wi-Fi security recognizer and security-level policy.
 *
 * WPA/WEP/open networks are marked insecure. WPA2 is the minimum acceptable
 * protected protocol; WPA3 is classified as strong. Unknown or malformed
 * advertisements are not silently treated as open or secure.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>
#include <sys/errno.h>

#include "IOWifiSecurity.h"

int
IOWifiSecurityRecognize(const struct IOWifiSecurityAdvertisement *ad,
    struct IOWifiSecurityResult *result)
{
	if (ad == NULL || result == NULL)
		return (EINVAL);

	result->protocol = IOWIFI_SECURITY_UNKNOWN;
	result->level = IOWIFI_SECURITY_LEVEL_UNKNOWN;
	result->insecure = false;

	if (IOWifiWPA3SecurityMatch(ad)) {
		result->protocol = IOWIFI_SECURITY_WPA3;
		result->level = IOWIFI_SECURITY_LEVEL_STRONG;
	} else if (IOWifiWPA2SecurityMatch(ad)) {
		result->protocol = IOWIFI_SECURITY_WPA2;
		result->level = IOWIFI_SECURITY_LEVEL_ACCEPTABLE;
	} else if (IOWifiWPASecurityMatch(ad)) {
		result->protocol = IOWIFI_SECURITY_WPA;
		result->level = IOWIFI_SECURITY_LEVEL_INSECURE;
	} else if (IOWifiWEPSecurityMatch(ad)) {
		result->protocol = IOWIFI_SECURITY_WEP;
		result->level = IOWIFI_SECURITY_LEVEL_INSECURE;
	} else if (!ad->privacy && !ad->rsn_present && !ad->wpa_present) {
		result->protocol = IOWIFI_SECURITY_OPEN;
		result->level = IOWIFI_SECURITY_LEVEL_INSECURE;
	} else {
		return (ENOTSUP);
	}

	result->insecure =
	    result->protocol < IOWIFI_SECURITY_WPA2;
	return (0);
}
