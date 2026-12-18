/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 * OpenLSD modification notice: launchp IPC protocol.
 */
#ifndef OPENLSD_LAUNCHP_PROTOCOL_H
#define OPENLSD_LAUNCHP_PROTOCOL_H

#include <stdint.h>

#define LAUNCHP_ENDPOINT 0x4c505031u
#define LAUNCHP_APP_ID_MAX 96

struct launchp_request {
    char app_id[LAUNCHP_APP_ID_MAX];
};

struct launchp_reply {
    int32_t pid;
};

#endif
