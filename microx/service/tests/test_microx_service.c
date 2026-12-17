/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors
 * All rights reserved.
 * OpenLSD modification notice: this is an OpenLSD test addition to the
 * modified FreeBSD-derived source tree; it is not upstream FreeBSD.
 */
#define _POSIX_C_SOURCE 200809L
#include "microx_service.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
static int echo_handler(uint32_t endpoint, uint64_t id, const void *request,
    size_t request_size, void *reply, size_t *reply_size, void *context)
{
    (void)endpoint; (void)id; (void)context;
    if (request_size == 4 && memcmp(request, "fail", 4) == 0) { errno = EINVAL; return -1; }
    if (*reply_size < request_size) return -1;
    memcpy(reply, request, request_size);
    *reply_size = request_size;
    return 0;
}
static int crash_once(const char *counter)
{
    FILE *fp = fopen(counter, "a");
    if (!fp) return 2;
    fputs("restart\n", fp);
    fclose(fp);
    return 0;
}
int main(int argc, char **argv)
{
    const char *path = "/tmp/microx-ipc-test.sock";
    const char payload[] = "isolated-service-rpc";
    char reply[64] = {0};
    size_t reply_size = sizeof(reply);
    pid_t child;
    int status;
    if (argc == 3 && strcmp(argv[1], "--crash") == 0) return crash_once(argv[2]);
    unlink(path);
    child = fork();
    if (child < 0) { perror("fork"); return 1; }
    if (child == 0) _exit(microx_service_serve(path, 7, echo_handler, NULL) == 0 ? 0 : 1);
    for (int i = 0; i < 100; i++) {
        if (microx_call(path, 7, payload, sizeof(payload), reply, &reply_size, 100) == 0) break;
        if (errno != ENOENT && errno != ECONNREFUSED && errno != ETIMEDOUT) {
            perror("microx_call"); kill(child, SIGTERM); waitpid(child, NULL, 0); return 1;
        }
        { struct timespec pause = { .tv_sec = 0, .tv_nsec = 10000000L }; nanosleep(&pause, NULL); }
    }
    if (reply_size != sizeof(payload) || memcmp(reply, payload, sizeof(payload)) != 0) {
        fprintf(stderr, "echo RPC returned incorrect payload\n"); kill(child, SIGTERM); waitpid(child, NULL, 0); return 1;
    }
    reply_size = sizeof(reply);
    if (microx_call(path, 7, "fail", 4, reply, &reply_size, 500) == 0 || errno != EINVAL) {
        fprintf(stderr, "service error reply was not propagated\n"); kill(child, SIGTERM); waitpid(child, NULL, 0); return 1;
    }
    if (microx_call(path, 7, payload, MICROX_IPC_MAX_PAYLOAD + 1u, reply, &reply_size, 500) == 0 || errno != EMSGSIZE) {
        fprintf(stderr, "oversized request was not rejected\n"); kill(child, SIGTERM); waitpid(child, NULL, 0); return 1;
    }
    kill(child, SIGTERM);
    waitpid(child, &status, 0);
    unlink(path);
    {
        const char *counter = "/tmp/microx-supervisor-test.count";
        char *child_argv[] = { argv[0], "--crash", (char *)counter, NULL };
        struct microx_service_spec spec = {
            .name = "crash-test", .socket_path = "/tmp/microx-crash-test.sock",
            .program = argv[0], .argv = child_argv, .endpoint = 8,
            .restart_delay_ms = 10, .max_restarts = 2
        };
        FILE *fp;
        int lines = 0;
        pid_t supervisor;
        unlink(counter);
        supervisor = fork();
        if (supervisor < 0) { perror("fork supervisor"); return 1; }
        if (supervisor == 0) _exit(microx_supervisor_run(&spec, 1) == -1 ? 0 : 1);
        if (waitpid(supervisor, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            fprintf(stderr, "supervisor did not enforce restart limit\n"); return 1;
        }
        fp = fopen(counter, "r");
        if (!fp) { perror("open restart counter"); return 1; }
        while (!feof(fp)) { int c = fgetc(fp); if (c == '\n') lines++; }
        fclose(fp); unlink(counter);
        if (lines != 3) { fprintf(stderr, "expected initial start plus 2 restarts, got %d\n", lines); return 1; }
    }
    {
        struct microx_service_spec duplicate[2] = {
            { .name = "one", .socket_path = "/tmp/microx-one.sock",
              .program = argv[0], .endpoint = 11 },
            { .name = "two", .socket_path = "/tmp/microx-two.sock",
              .program = argv[0], .endpoint = 11 }
        };
        if (microx_supervisor_run(duplicate, 2) == 0 || errno != EEXIST) {
            fprintf(stderr, "duplicate endpoint configuration was accepted\n");
            return 1;
        }
        if (geteuid() != 0) {
            duplicate[0].drop_privileges = 1;
            if (microx_supervisor_run(duplicate, 1) == 0 || errno != EINVAL) {
                fprintf(stderr, "unprivileged supervisor accepted UID/GID drop\n");
                return 1;
            }
        }
    }
    puts("microx IPC transport and supervisor tests passed");
    return 0;
}
