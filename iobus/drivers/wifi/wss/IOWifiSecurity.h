/*
 * IOWifiSecurity.h
 *
 * Wi-Fi security advertisement recognition for XUL I/O Bus.
 *
 * Copyright (c) OpenLSD contributors.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef _IOBUS_IOWIFISECURITY_H_
#define _IOBUS_IOWIFISECURITY_H_

#include <sys/types.h>

enum IOWifiSecurityProtocol {
	IOWIFI_SECURITY_UNKNOWN = 0,
	IOWIFI_SECURITY_OPEN,
	IOWIFI_SECURITY_WEP,
	IOWIFI_SECURITY_WPA,
	IOWIFI_SECURITY_WPA2,
	IOWIFI_SECURITY_WPA3
};

enum IOWifiSecurityLevel {
	IOWIFI_SECURITY_LEVEL_UNKNOWN = 0,
	IOWIFI_SECURITY_LEVEL_INSECURE,
	IOWIFI_SECURITY_LEVEL_ACCEPTABLE,
	IOWIFI_SECURITY_LEVEL_STRONG
};

/*
 * These fields are parsed from beacon/probe-response information elements by
 * the scan layer. They are observations, not credentials or key material.
 */
struct IOWifiSecurityAdvertisement {
	bool privacy;
	bool rsn_present;
	bool wpa_present;
	bool rsn_psk;
	bool rsn_8021x;
	bool sae;
	bool wpa3_8021x;
	bool pmf_capable;
	bool pmf_required;
};

struct IOWifiSecurityResult {
	enum IOWifiSecurityProtocol protocol;
	enum IOWifiSecurityLevel level;
	bool insecure;
};

bool IOWifiWPA3SecurityMatch(const struct IOWifiSecurityAdvertisement *);
bool IOWifiWPA2SecurityMatch(const struct IOWifiSecurityAdvertisement *);
bool IOWifiWPASecurityMatch(const struct IOWifiSecurityAdvertisement *);
bool IOWifiWEPSecurityMatch(const struct IOWifiSecurityAdvertisement *);
int IOWifiSecurityRecognize(const struct IOWifiSecurityAdvertisement *,
    struct IOWifiSecurityResult *);
int IOWifiSecurityRecognizeIEs(const uint8_t *, size_t, bool,
    struct IOWifiSecurityResult *);

#endif /* _IOBUS_IOWIFISECURITY_H_ */
