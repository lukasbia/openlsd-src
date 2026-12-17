/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors
 * All rights reserved.
 * OpenLSD modification notice: this file is an OpenLSD addition to the
 * modified FreeBSD-derived source tree; it is not upstream FreeBSD.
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
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
parse_id(const char *text, unsigned long max, unsigned long *value)
{
    char *end;
    unsigned long parsed;
    errno = 0;
    parsed = strtoul(text, &end, 10);
    if (errno != 0 || text[0] == '\0' || *end != '\0' || parsed > max)
        return -1;
    *value = parsed;
    return 0;
}

int
main(int argc, char **argv)
{
    struct microx_service_spec spec;
    unsigned long endpoint, uid_value = 0, gid_value = 0;
    int have_uid = 0, have_gid = 0, argi = 4, result;

    if (argc < 5) {
        (void)fprintf(stderr,
            "usage: %s <name> <endpoint-id> <socket-path> "
            "[--uid UID --gid GID] <program> [args...]\n", argv[0]);
        return 2;
    }
    if (parse_id(argv[2], UINT32_MAX, &endpoint) < 0 || endpoint == 0) {
        (void)fprintf(stderr, "%s: invalid endpoint ID: %s\n", argv[0], argv[2]);
        return 2;
    }
    while (argi < argc && strncmp(argv[argi], "--", 2) == 0) {
        if (strcmp(argv[argi], "--uid") == 0 && argi + 1 < argc &&
            !have_uid && parse_id(argv[argi + 1], (unsigned long)(uid_t)-1,
                &uid_value) == 0) {
            have_uid = 1;
            argi += 2;
        } else if (strcmp(argv[argi], "--gid") == 0 && argi + 1 < argc &&
            !have_gid && parse_id(argv[argi + 1], (unsigned long)(gid_t)-1,
                &gid_value) == 0) {
            have_gid = 1;
            argi += 2;
        } else {
            (void)fprintf(stderr, "%s: invalid or incomplete option: %s\n",
                argv[0], argv[argi]);
            return 2;
        }
    }
    if (argi >= argc || have_uid != have_gid) {
        (void)fprintf(stderr,
            "%s: provide a program and both --uid and --gid, or neither\n",
            argv[0]);
        return 2;
    }
    memset(&spec, 0, sizeof(spec));
    spec.name = argv[1];
    spec.endpoint = (uint32_t)endpoint;
    spec.socket_path = argv[3];
    spec.program = argv[argi];
    spec.argv = &argv[argi];
    spec.restart_delay_ms = 250;
    spec.max_restarts = 10;
    if (have_uid) {
        spec.run_uid = (uid_t)uid_value;
        spec.run_gid = (gid_t)gid_value;
        spec.drop_privileges = 1;
    }
    result = microx_supervisor_run(&spec, 1);
    if (result < 0) {
        perror("microx_supervisor_run");
        return 1;
    }
    return 0;
}
