/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 * OpenLSD BSD process execution adapter.
 */
#ifndef OPENLSD_LAUNCHP_BSD_EXEC_H
#define OPENLSD_LAUNCHP_BSD_EXEC_H

#include <sys/types.h>

int launchp_bsd_exec(int bundle_fd, const char *relative_path,
    const char *app_id, pid_t *pid_out);

#endif
