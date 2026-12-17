/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors
 * All rights reserved.
 *
 * OpenLSD modification notice: this file is an OpenLSD addition to the
 * modified FreeBSD-derived source tree. It is not part of upstream FreeBSD.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DAMAGES ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE.
 */
#define _POSIX_C_SOURCE 200809L
#include "microx_service.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

int
main(int argc, char **argv)
{
    struct microx_service_spec spec;
    char *end;
    unsigned long endpoint;
    int result;

    if (argc < 5) {
        (void)fprintf(stderr,
            "usage: %s <name> <endpoint-id> <socket-path> <program> [args...]
",
            argv[0]);
        return 2;
    }

    errno = 0;
    endpoint = strtoul(argv[2], &end, 10);
    if (errno != 0 || *argv[2] == '\0' || *end != '\0' ||
        endpoint == 0 || endpoint > UINT32_MAX) {
        (void)fprintf(stderr, "%s: invalid endpoint ID: %s
", argv[0],
            argv[2]);
        return 2;
    }

    spec.name = argv[1];
    spec.endpoint = (uint32_t)endpoint;
    spec.socket_path = argv[3];
    spec.program = argv[4];
    spec.argv = &argv[4];
    spec.restart_delay_ms = 250;
    spec.max_restarts = 0;

    result = microx_supervisor_run(&spec, 1);
    if (result < 0) {
        perror("microx_supervisor_run");
        return 1;
    }
    return 0;
}
