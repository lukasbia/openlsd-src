/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors
 * All rights reserved.
 * OpenLSD modification notice: this is an OpenLSD addition to the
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
#include "microx_service.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int
handle_echo(uint32_t endpoint, uint64_t request_id, const void *request,
    size_t request_size, void *reply, size_t *reply_size, void *context)
{
    (void)endpoint; (void)request_id; (void)context;
    if (request_size > *reply_size) { errno = EMSGSIZE; return -1; }
    memcpy(reply, request, request_size);
    *reply_size = request_size;
    return 0;
}
int
main(int argc, char **argv)
{
    const char *socket_path = argc > 1 ? argv[1] : "/tmp/microx-echo.sock";
    char *end;
    unsigned long endpoint = 1;

    if (argc > 3) {
        (void)fprintf(stderr, "usage: %s [socket-path [endpoint-id]]\n",
            argv[0]);
        return 2;
    }
    if (argc > 2) {
        errno = 0;
        endpoint = strtoul(argv[2], &end, 10);
        if (errno != 0 || argv[2][0] == '\0' || *end != '\0' ||
            endpoint == 0 || endpoint > UINT32_MAX) {
            (void)fprintf(stderr, "%s: invalid endpoint ID\n", argv[0]);
            return 2;
        }
    }
    return microx_service_serve(socket_path, (uint32_t)endpoint,
        handle_echo, NULL) == 0 ? 0 : 1;
}
