/*
 * IOWifiPHYClassify.c
 *
 * Classify the PHY generation advertised by a beacon/probe-response IE set.
 * This is capability recognition only; chipset firmware and MAC/PHY engines
 * remain the responsibility of the vendor backend.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <sys/param.h>
#include <sys/types.h>
#include <sys/systm.h>
#include <sys/errno.h>

#include "IOWifiType.h"

#define IOWIFI_ELEMID_HTCAP 45
#define IOWIFI_ELEMID_VHTCAP 191
#define IOWIFI_ELEMID_EXT 255
#define IOWIFI_EXT_HE_CAP 35
#define IOWIFI_EXT_EHT_CAP 108

static int
iowifi_frequency_band(uint32_t frequency, uint32_t *band,
    enum IOWifiBand *result_band)
{
	if (frequency >= 2400 && frequency <= 2500) {
		*band = IOWIFI_BAND_2GHZ;
		*result_band = IOWIFI_BAND_RESULT_2GHZ;
	} else if (frequency >= 4900 && frequency < 5925) {
		*band = IOWIFI_BAND_5GHZ;
		*result_band = IOWIFI_BAND_RESULT_5GHZ;
	} else if (frequency >= 5925 && frequency <= 7125) {
		*band = IOWIFI_BAND_6GHZ;
		*result_band = IOWIFI_BAND_RESULT_6GHZ;
	} else {
		return (EAFNOSUPPORT);
	}
	return (0);
}

int
IOWifiPHYClassifyIEs(const uint8_t *ies, size_t length, uint32_t frequency,
    struct IOWifiPHYResult *result)
{
	struct IOWifiPHYCapabilities caps;
	enum IOWifiBand result_band;
	uint32_t band;
	bool ht, vht, he, eht;
	size_t offset;
	int error;

	if (ies == NULL || result == NULL)
		return (EINVAL);
	result->generation = IOWIFI_PHY_UNKNOWN;
	result->band = IOWIFI_BAND_UNKNOWN;
	error = iowifi_frequency_band(frequency, &band, &result_band);
	if (error != 0)
		return (error);

	memset(&caps, 0, sizeof(caps));
	caps.bands = band;
	ht = vht = he = eht = false;
	for (offset = 0; offset < length;) {
		uint8_t id, elen;
		const uint8_t *body;

		if (length - offset < 2)
			return (EINVAL);
		id = ies[offset];
		elen = ies[offset + 1];
		if ((size_t)elen > length - offset - 2)
			return (EINVAL);
		body = &ies[offset + 2];
		if (id == IOWIFI_ELEMID_HTCAP && elen >= 26)
			ht = true;
		else if (id == IOWIFI_ELEMID_VHTCAP && elen >= 12)
			vht = true;
		else if (id == IOWIFI_ELEMID_EXT && elen >= 2) {
			if (body[0] == IOWIFI_EXT_HE_CAP && elen >= 22)
				he = true;
			else if (body[0] == IOWIFI_EXT_EHT_CAP && elen >= 14)
				eht = true;
		}
		offset += (size_t)elen + 2;
	}
	if (ht)
		caps.phy_caps |= IOWIFI_PHY_CAP_HT;
	if (vht)
		caps.phy_caps |= IOWIFI_PHY_CAP_VHT;
	if (he)
		caps.phy_caps |= IOWIFI_PHY_CAP_HE;
	if (eht)
		caps.phy_caps |= IOWIFI_PHY_CAP_EHT;
	if ((caps.phy_caps & (IOWIFI_PHY_CAP_HT | IOWIFI_PHY_CAP_VHT |
	    IOWIFI_PHY_CAP_HE | IOWIFI_PHY_CAP_EHT)) == 0) {
		if (band == IOWIFI_BAND_2GHZ)
			caps.phy_caps |= IOWIFI_PHY_CAP_DSSS | IOWIFI_PHY_CAP_OFDM;
		else if (band == IOWIFI_BAND_5GHZ)
			caps.phy_caps |= IOWIFI_PHY_CAP_OFDM;
	}
	if (IOWifi80211beMatch(&caps, band))
		result->generation = IOWIFI_PHY_WIFI7;
	else if (IOWifi80211ax6EMatch(&caps, band))
		result->generation = IOWIFI_PHY_WIFI6E;
	else if (IOWifi80211ax6Match(&caps, band))
		result->generation = IOWIFI_PHY_WIFI6;
	else if (IOWifi80211acMatch(&caps, band))
		result->generation = vht ? IOWIFI_PHY_WIFI5 : IOWIFI_PHY_LEGACY;
	else
		return (ENOTSUP);
	result->band = result_band;
	return (0);
}
