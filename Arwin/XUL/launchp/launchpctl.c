/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 * OpenLSD modification notice: OpenLSD application launch client.
 */
#define _POSIX_C_SOURCE 200809L
#include "microx_service.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/un.h>
#define LAUNCHP_ENDPOINT 0x4c505031u
#define APP_ID_MAX 96
struct launchp_request { char app_id[APP_ID_MAX]; };
struct launchp_reply { int32_t pid; };

int
main(int argc, char **argv)
{
    struct launchp_request request;
    struct launchp_reply reply;
    const char *runtime;
    char socket_path[sizeof(((struct sockaddr_un *)0)->sun_path)];
    size_t reply_size = sizeof(reply), i;

    if (argc != 3 || strcmp(argv[1], "open") != 0) {
        fprintf(stderr, "usage: %s open app-id\n", argv[0]);
        return 2;
    }
    if (strlen(argv[2]) == 0 || strlen(argv[2]) >= sizeof(request.app_id))
        return 2;
    for (i = 0; argv[2][i] != '\0'; i++) {
        unsigned char c = (unsigned char)argv[2][i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-'))
            return 2;
    }
    runtime = getenv("XDG_RUNTIME_DIR");
    if (runtime == NULL || runtime[0] != '/') {
        fprintf(stderr, "%s: XDG_RUNTIME_DIR must be an absolute path\n", argv[0]);
        return 1;
    }
    if (snprintf(socket_path, sizeof(socket_path), "%s/launchp.sock", runtime)
        >= (int)sizeof(socket_path))
        return 1;
    memset(&request, 0, sizeof(request));
    strcpy(request.app_id, argv[2]);
    if (microx_call(socket_path, LAUNCHP_ENDPOINT, &request, sizeof(request),
        &reply, &reply_size, 5000) < 0) {
        perror("launchpctl");
        return 1;
    }
    if (reply_size != sizeof(reply) || reply.pid <= 0)
        return 1;
    printf("%d\n", reply.pid);
    return 0;
}
