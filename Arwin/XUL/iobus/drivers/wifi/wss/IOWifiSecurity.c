/*
 * IOWifiSecurity.c
 *
 * WPA/RSN information-element parser and ordered security policy.
 * All parsing is bounds checked; unknown AKM suites are not promoted to a
 * known security level. WPA/WEP/open are insecure; WPA2 is the minimum
 * acceptable protected protocol.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>
#include <sys/systm.h>
#include <sys/errno.h>

#include "IOWifiSecurity.h"

#define IOWIFI_ELEMID_RSN       48
#define IOWIFI_ELEMID_VENDOR   221
#define IOWIFI_RSN_AKM_OUI_0   0x00
#define IOWIFI_RSN_AKM_OUI_1   0x0f
#define IOWIFI_RSN_AKM_OUI_2   0xac
#define IOWIFI_WPA_OUI_0       0x00
#define IOWIFI_WPA_OUI_1       0x50
#define IOWIFI_WPA_OUI_2       0xf2
#define IOWIFI_RSN_CAP_MFPR    0x0040
#define IOWIFI_RSN_CAP_MFPC    0x0080

static uint16_t
iowifi_get_le16(const uint8_t *p)
{
	return ((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static bool
iowifi_rsn_oui(const uint8_t *suite)
{
	return (suite[0] == IOWIFI_RSN_AKM_OUI_0 &&
	    suite[1] == IOWIFI_RSN_AKM_OUI_1 &&
	    suite[2] == IOWIFI_RSN_AKM_OUI_2);
}

static bool
iowifi_wpa_oui(const uint8_t *suite)
{
	return (suite[0] == IOWIFI_WPA_OUI_0 &&
	    suite[1] == IOWIFI_WPA_OUI_1 &&
	    suite[2] == IOWIFI_WPA_OUI_2);
}

static int
iowifi_parse_rsn(const uint8_t *ie, size_t total,
    struct IOWifiSecurityAdvertisement *ad)
{
	const uint8_t *p, *end;
	uint16_t count, caps;
	u_int i;

	if (total < 2 || ie[0] != IOWIFI_ELEMID_RSN ||
	    (size_t)ie[1] + 2 != total)
		return (EINVAL);
	p = ie + 2;
	end = ie + total;
	if ((size_t)(end - p) < 2 + 4 + 2)
		return (EINVAL);
	if (iowifi_get_le16(p) != 1)
		return (ENOTSUP);
	p += 2 + 4;

	count = iowifi_get_le16(p);
	p += 2;
	if (count == 0 || (size_t)(end - p) < (size_t)count * 4 + 2)
		return (EINVAL);
	p += (size_t)count * 4;

	count = iowifi_get_le16(p);
	p += 2;
	if (count == 0 || (size_t)(end - p) < (size_t)count * 4)
		return (EINVAL);
	ad->rsn_present = true;
	for (i = 0; i < count; i++, p += 4) {
		uint8_t type;

		if (!iowifi_rsn_oui(p))
			continue;
		type = p[3];
		switch (type) {
		case 1: case 3: case 5:
			ad->rsn_8021x = true;
			break;
		case 2: case 4: case 6:
			ad->rsn_psk = true;
			break;
		case 8: case 9:
			ad->sae = true;
			break;
		case 11: case 12:
			ad->wpa3_8021x = true;
			break;
		default:
			break;
		}
	}

	/*
	 * RSN capabilities, PMKID list, and group-management cipher are optional,
	 * but when present each field must be complete and ordered.
	 */
	if (p != end) {
		if ((size_t)(end - p) < 2)
			return (EINVAL);
		caps = iowifi_get_le16(p);
		ad->pmf_required = (caps & IOWIFI_RSN_CAP_MFPR) != 0;
		ad->pmf_capable = (caps & IOWIFI_RSN_CAP_MFPC) != 0;
		if (ad->pmf_required && !ad->pmf_capable)
			return (EINVAL);
		p += 2;
	}
	if (p != end) {
		if ((size_t)(end - p) < 2)
			return (EINVAL);
		count = iowifi_get_le16(p);
		p += 2;
		if ((size_t)(end - p) < (size_t)count * 16)
			return (EINVAL);
		p += (size_t)count * 16;
	}
	if (p != end) {
		if (!ad->pmf_capable || (size_t)(end - p) != 4)
			return (EINVAL);
		p += 4;
	}
	return (p == end ? 0 : EINVAL);
}

static int
iowifi_parse_wpa(const uint8_t *ie, size_t total,
    struct IOWifiSecurityAdvertisement *ad)
{
	const uint8_t *p, *end;
	uint16_t count;
	bool found_akm;
	u_int i;

	if (total < 2 || ie[0] != IOWIFI_ELEMID_VENDOR ||
	    (size_t)ie[1] + 2 != total || ie[1] < 4 + 2 + 4 + 2 + 4 + 2)
		return (EINVAL);
	p = ie + 2;
	end = ie + total;
	if (!iowifi_wpa_oui(p) || p[3] != 1)
		return (ENOENT);
	p += 4;
	if ((size_t)(end - p) < 2 + 4 + 2)
		return (EINVAL);
	if (iowifi_get_le16(p) != 1)
		return (ENOTSUP);
	p += 2 + 4;

	count = iowifi_get_le16(p);
	p += 2;
	if (count == 0 || (size_t)(end - p) < (size_t)count * 4 + 2)
		return (EINVAL);
	p += (size_t)count * 4;

	count = iowifi_get_le16(p);
	p += 2;
	if (count == 0 || (size_t)(end - p) < (size_t)count * 4)
		return (EINVAL);
	/*
	 * Any recognized WPA1 AKM selector is enough to classify this as WPA1;
	 * uncommon selector types remain insecure rather than being called WEP.
	 */
	found_akm = false;
	for (i = 0; i < count; i++, p += 4)
		if (iowifi_wpa_oui(p))
			found_akm = true;
	ad->wpa_present = found_akm;
	return (found_akm ? 0 : ENOTSUP);
}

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
	result->insecure = result->protocol < IOWIFI_SECURITY_WPA2;
	return (0);
}

int
IOWifiSecurityRecognizeIEs(const uint8_t *ies, size_t length, bool privacy,
    struct IOWifiSecurityResult *result)
{
	struct IOWifiSecurityAdvertisement ad;
	size_t offset;

	if (ies == NULL || result == NULL)
		return (EINVAL);
	memset(&ad, 0, sizeof(ad));
	ad.privacy = privacy;
	for (offset = 0; offset < length;) {
		uint8_t id, elen;
		const uint8_t *ie;
		size_t total;
		int error;

		if (length - offset < 2)
			return (EINVAL);
		id = ies[offset];
		elen = ies[offset + 1];
		total = (size_t)elen + 2;
		if (total > length - offset)
			return (EINVAL);
		ie = ies + offset;
		if (id == IOWIFI_ELEMID_RSN) {
			if (ad.rsn_present)
				return (EINVAL);
			error = iowifi_parse_rsn(ie, total, &ad);
			if (error != 0)
				return (error);
		} else if (id == IOWIFI_ELEMID_VENDOR && elen >= 4 &&
		    iowifi_wpa_oui(ie + 2) && ie[5] == 1) {
			if (ad.wpa_present)
				return (EINVAL);
			error = iowifi_parse_wpa(ie, total, &ad);
			if (error != 0)
				return (error);
		}
		offset += total;
	}
	return (IOWifiSecurityRecognize(&ad, result));
}
