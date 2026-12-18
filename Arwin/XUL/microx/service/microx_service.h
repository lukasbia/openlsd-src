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
#ifndef MICROX_SERVICE_H
#define MICROX_SERVICE_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
#define MICROX_IPC_VERSION       1u
#define MICROX_IPC_MAX_PAYLOAD   (64u * 1024u)
#define MICROX_IPC_DEFAULT_MODE  0600
#define MICROX_IPC_F_REQUEST     1u
#define MICROX_IPC_F_REPLY       2u
#define MICROX_IPC_F_ERROR       3u
struct microx_message {
    uint16_t version;
    uint16_t type;
    uint32_t endpoint;
    uint64_t request_id;
    int32_t status;
    uint32_t payload_size;
};
/* Return 0 on success; return -1 and set errno to send an IPC error. */
typedef int (*microx_request_fn)(uint32_t endpoint, uint64_t request_id,
    const void *request, size_t request_size, void *reply,
    size_t *reply_size, void *context);
int microx_service_serve(const char *socket_path, uint32_t endpoint,
    microx_request_fn handler, void *context);
int microx_call(const char *socket_path, uint32_t endpoint,
    const void *request, size_t request_size, void *reply,
    size_t *reply_size, int timeout_ms);
struct microx_service_spec {
    const char *name;
    const char *socket_path;
    const char *program;
    char *const *argv;
    uint32_t endpoint;
    unsigned restart_delay_ms;
    unsigned max_restarts;
    uid_t run_uid;
    gid_t run_gid;
    int drop_privileges;
};
int microx_supervisor_run(const struct microx_service_spec *services,
    size_t service_count);
#ifdef __cplusplus
}
#endif
#endif
