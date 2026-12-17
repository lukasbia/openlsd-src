/*
 * IOWifiType.h
 *
 * IEEE 802.11 PHY-generation capability classification for XUL I/O Bus.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _IOBUS_IOWIFITYPE_H_
#define _IOBUS_IOWIFITYPE_H_

#include <sys/types.h>

/* Band bits describe where the advertised PHY can operate. */
#define IOWIFI_BAND_2GHZ 0x01
#define IOWIFI_BAND_5GHZ 0x02
#define IOWIFI_BAND_6GHZ 0x04

#define IOWIFI_PHY_CAP_DSSS 0x0001
#define IOWIFI_PHY_CAP_OFDM 0x0002
#define IOWIFI_PHY_CAP_HT   0x0004
#define IOWIFI_PHY_CAP_VHT  0x0008
#define IOWIFI_PHY_CAP_HE   0x0010
#define IOWIFI_PHY_CAP_EHT  0x0020

struct IOWifiPHYCapabilities {
	uint32_t bands;
	uint32_t phy_caps;
};

/*
 * Match functions return true only when the advertised capabilities and
 * operating band satisfy that generation's requirements. Call in descending
 * order (be, ax-6e, ax, ac/legacy) when selecting a primary PHY profile.
 */
bool IOWifi80211beMatch(const struct IOWifiPHYCapabilities *, uint32_t);
bool IOWifi80211ax6EMatch(const struct IOWifiPHYCapabilities *, uint32_t);
bool IOWifi80211ax6Match(const struct IOWifiPHYCapabilities *, uint32_t);
bool IOWifi80211acMatch(const struct IOWifiPHYCapabilities *, uint32_t);

#endif /* _IOBUS_IOWIFITYPE_H_ */
