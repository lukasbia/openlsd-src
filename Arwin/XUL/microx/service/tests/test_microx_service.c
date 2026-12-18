/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors
 * All rights reserved.
 * OpenLSD modification notice: this is an OpenLSD test addition to the
 * modified FreeBSD-derived source tree; it is not upstream FreeBSD.
 */
#define _GNU_SOURCE
#define _DEFAULT_SOURCE
#if !defined(__FreeBSD__)
#define _POSIX_C_SOURCE 200809L
#endif
#include "microx_service.h"
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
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
static int
report_supplementary_groups(const char *path)
{
    char value[32];
    int count, fd, length;

    count = getgroups(0, NULL);
    if (count < 0)
        return 2;
    length = snprintf(value, sizeof(value), "%d:%s", count,
        getenv("MICROX_TEST_SECRET") == NULL ? "clean" : "leaked");
    if (length < 0 || (size_t)length >= sizeof(value))
        return 2;
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return 2;
    if (write(fd, value, (size_t)length) != length) {
        close(fd);
        return 2;
    }
    close(fd);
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
static int fault_handler(uint32_t endpoint, uint64_t id, const void *request,
    size_t request_size, void *reply, size_t *reply_size, void *context)
{
    (void)endpoint; (void)id; (void)context;
    if (request_size == 5 && memcmp(request, "crash", 5) == 0)
        raise(SIGKILL);
    if (request_size == 4 && memcmp(request, "ping", 4) == 0) {
        if (*reply_size < 4) { errno = EMSGSIZE; return -1; }
        memcpy(reply, "pong", 4); *reply_size = 4; return 0;
    }
    errno = EINVAL; return -1;
}
static int test_echo_handler(uint32_t endpoint, uint64_t id, const void *request,
    size_t request_size, void *reply, size_t *reply_size, void *context)
{
    (void)endpoint; (void)id; (void)context;
    if (*reply_size < request_size) { errno = EMSGSIZE; return -1; }
    memcpy(reply, request, request_size); *reply_size = request_size; return 0;
}
static const char *worker_marker;
static void worker_stop(int signo)
{
    int fd;
    (void)signo;
    fd = open(worker_marker, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        if (write(fd, "stopped", 7) != 7)
            _exit(1);
        (void)close(fd);
    }
    _exit(0);
}
static int serve_mode(int argc, char **argv, int fault)
{
    char *end; unsigned long endpoint;
    pid_t worker;
    if (argc != 4 && !(argc == 5 && !fault)) return 2;
    errno = 0; endpoint = strtoul(argv[3], &end, 10);
    if (errno != 0 || argv[3][0] == '\0' || *end != '\0' || endpoint == 0 || endpoint > UINT32_MAX) return 2;
    if (argc == 5) {
        worker = fork();
        if (worker < 0) return 2;
        if (worker == 0) {
            struct sigaction sa;
            worker_marker = argv[4];
            memset(&sa, 0, sizeof(sa));
            sa.sa_handler = worker_stop;
            sigemptyset(&sa.sa_mask);
            if (sigaction(SIGTERM, &sa, NULL) < 0) _exit(2);
            {
                int fd = open(worker_marker, O_WRONLY | O_CREAT | O_TRUNC, 0600);
                if (fd < 0) _exit(2);
                if (write(fd, "ready", 5) != 5)
                    _exit(2);
                (void)close(fd);
            }
            for (;;) pause();
        }
    }
    if (microx_service_serve(argv[2], (uint32_t)endpoint,
        fault ? fault_handler : test_echo_handler, NULL) < 0) {
        perror("microx_service_serve");
        return 1;
    }
    return 0;
}
static int wait_reply(const char *path, uint32_t endpoint, const void *request, size_t request_size, const void *expected, size_t expected_size)
{
    unsigned attempt;
    for (attempt = 0; attempt < 300; attempt++) {
        char reply[64]; size_t reply_size = sizeof(reply);
        if (microx_call(path, endpoint, request, request_size, reply, &reply_size, 100) == 0) {
            if (reply_size == expected_size && memcmp(reply, expected, expected_size) == 0) return 0;
            errno = EPROTO; return -1;
        }
        if (errno != ENOENT && errno != ECONNREFUSED && errno != ETIMEDOUT && errno != ECONNRESET) return -1;
        { struct timespec pause = { .tv_sec = 0, .tv_nsec = 10000000L }; nanosleep(&pause, NULL); }
    }
    errno = ETIMEDOUT; return -1;
}
static int test_service_crash_isolation(const char *self)
{
    char fault_path[100], stable_path[100], worker_path[100];
    char executable[PATH_MAX];
    char *fault_argv[5], *stable_argv[6];
    struct microx_service_spec specs[2];
    pid_t supervisor; int status; char reply[16]; size_t reply_size;
    if (realpath(self, executable) == NULL)
        return -1;
    (void)snprintf(fault_path, sizeof(fault_path), "/tmp/microx-fault-%ld.sock", (long)getpid());
    (void)snprintf(stable_path, sizeof(stable_path), "/tmp/microx-stable-%ld.sock", (long)getpid());
    (void)snprintf(worker_path, sizeof(worker_path), "/tmp/microx-worker-%ld.stopped", (long)getpid());
    (void)unlink(fault_path);
    (void)unlink(stable_path);
    (void)unlink(worker_path);
    fault_argv[0]=executable; fault_argv[1]="--serve-fault"; fault_argv[2]=fault_path; fault_argv[3]="8"; fault_argv[4]=NULL;
    stable_argv[0]=executable; stable_argv[1]="--serve-echo"; stable_argv[2]=stable_path; stable_argv[3]="9"; stable_argv[4]=worker_path; stable_argv[5]=NULL;
    memset(specs, 0, sizeof(specs));
    specs[0].name="fault-injection"; specs[0].socket_path=fault_path; specs[0].program=executable; specs[0].argv=fault_argv; specs[0].endpoint=8; specs[0].restart_delay_ms=25; specs[0].max_restarts=1;
    specs[1].name="stable-peer"; specs[1].socket_path=stable_path; specs[1].program=executable; specs[1].argv=stable_argv; specs[1].endpoint=9; specs[1].restart_delay_ms=25; specs[1].max_restarts=5;
    supervisor=fork(); if (supervisor < 0) return -1;
    if (supervisor == 0) _exit(microx_supervisor_run(specs, 2) == 0 ? 0 : 1);
    if (wait_reply(fault_path, 8, "ping", 4, "pong", 4) < 0 ||
        wait_reply(stable_path, 9, "hello", 5, "hello", 5) < 0)
        goto fail;
    /* Allow the supervisor to observe both initial service socket inodes. */
    {
        struct timespec pause = { .tv_sec = 0, .tv_nsec = 50000000L };
        nanosleep(&pause, NULL);
    }
    {
        unsigned attempt;
        for (attempt = 0; attempt < 100 && access(worker_path, F_OK) < 0; attempt++) {
            struct timespec pause = { .tv_sec = 0, .tv_nsec = 10000000L };
            nanosleep(&pause, NULL);
        }
        if (access(worker_path, F_OK) < 0) { errno = ETIMEDOUT; goto fail; }
    }
    reply_size=sizeof(reply);
    if (microx_call(fault_path, 8, "crash", 5, reply, &reply_size, 500) == 0) { errno=EPROTO; goto fail; }
    if (wait_reply(fault_path, 8, "ping", 4, "pong", 4) < 0 ||
        wait_reply(stable_path, 9, "still", 5, "still", 5) < 0 ||
        waitpid(supervisor, &status, WNOHANG) != 0)
        goto fail;
    /* Let the supervisor record the restarted service's socket inode. */
    {
        struct timespec pause = { .tv_sec = 0, .tv_nsec = 50000000L };
        nanosleep(&pause, NULL);
    }

    /* Exhaust the faulting service's one-restart budget. Its peer must live. */
    reply_size = sizeof(reply);
    if (microx_call(fault_path, 8, "crash", 5, reply, &reply_size, 500) == 0) {
        errno = EPROTO;
        goto fail;
    }
    {
        unsigned attempt;
        for (attempt = 0; attempt < 200 && access(fault_path, F_OK) == 0;
            attempt++) {
            struct timespec pause = { .tv_sec = 0, .tv_nsec = 10000000L };
            nanosleep(&pause, NULL);
        }
        {
            struct timespec pause = { .tv_sec = 0, .tv_nsec = 100000000L };
            nanosleep(&pause, NULL);
        }
        if (access(fault_path, F_OK) == 0 ||
            wait_reply(stable_path, 9, "surviving-peer", 14,
                "surviving-peer", 14) < 0 ||
            waitpid(supervisor, &status, WNOHANG) != 0) {
            errno = ECHILD;
            goto fail;
        }
    }
    /*
     * Replace a live service pathname. Neither the service nor supervisor
     * may unlink the replacement during orderly shutdown.
     */
    if (unlink(stable_path) < 0)
        goto fail;
    {
        int replacement = open(stable_path, O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (replacement < 0)
            goto fail;
        (void)close(replacement);
    }
    (void)kill(supervisor, SIGTERM);
    if (waitpid(supervisor, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) { errno=ECHILD; return -1; }
    {
        struct stat replacement_st;
        if (lstat(stable_path, &replacement_st) < 0 ||
            !S_ISREG(replacement_st.st_mode)) {
            errno = EIO;
            return -1;
        }
        (void)unlink(stable_path);
    }
    {
        char stopped[8] = {0};
        ssize_t count;
        int fd = open(worker_path, O_RDONLY);
        if (fd < 0) { errno = ECHILD; return -1; }
        count = read(fd, stopped, sizeof(stopped));
        (void)close(fd);
        (void)unlink(worker_path);
        if (count != 7 || memcmp(stopped, "stopped", 7) != 0) {
            errno = ECHILD;
            return -1;
        }
    }
    return 0;
fail:
    (void)kill(supervisor, SIGTERM); (void)waitpid(supervisor, NULL, 0); return -1;
}
static int
test_exec_failure_isolation(const char *self)
{
    char failed_path[100], stable_path[100];
    char executable[PATH_MAX];
    char *stable_argv[5];
    struct microx_service_spec specs[2];
    pid_t supervisor;
    int status;

    if (realpath(self, executable) == NULL)
        return -1;
    (void)snprintf(failed_path, sizeof(failed_path),
        "/tmp/microx-exec-failed-%ld.sock", (long)getpid());
    (void)snprintf(stable_path, sizeof(stable_path),
        "/tmp/microx-exec-stable-%ld.sock", (long)getpid());
    (void)unlink(failed_path);
    (void)unlink(stable_path);

    stable_argv[0] = executable;
    stable_argv[1] = "--serve-echo";
    stable_argv[2] = stable_path;
    stable_argv[3] = "93";
    stable_argv[4] = NULL;
    memset(specs, 0, sizeof(specs));
    specs[0].name = "missing-executable";
    specs[0].socket_path = failed_path;
    specs[0].program = "/microx-test-executable-does-not-exist";
    specs[0].endpoint = 92;
    specs[0].max_restarts = 5;
    specs[1].name = "healthy-peer";
    specs[1].socket_path = stable_path;
    specs[1].program = executable;
    specs[1].argv = stable_argv;
    specs[1].endpoint = 93;

    /* A failed exec must be reported immediately with its original errno. */
    if (microx_supervisor_run(specs, 1) == 0 || errno != ENOENT) {
        errno = EPROTO;
        return -1;
    }

    supervisor = fork();
    if (supervisor < 0)
        return -1;
    if (supervisor == 0)
        _exit(microx_supervisor_run(specs, 2) == 0 ? 0 : 1);

    if (wait_reply(stable_path, 93, "exec-failure", 12,
        "exec-failure", 12) < 0 ||
        access(failed_path, F_OK) == 0 ||
        waitpid(supervisor, &status, WNOHANG) != 0) {
        int saved = errno ? errno : ECHILD;

        (void)kill(supervisor, SIGTERM);
        (void)waitpid(supervisor, NULL, 0);
        (void)unlink(failed_path);
        (void)unlink(stable_path);
        errno = saved;
        return -1;
    }
    (void)kill(supervisor, SIGTERM);
    if (waitpid(supervisor, &status, 0) < 0 ||
        !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        (void)unlink(failed_path);
        (void)unlink(stable_path);
        errno = ECHILD;
        return -1;
    }
    (void)unlink(failed_path);
    (void)unlink(stable_path);
    return 0;
}

static int
test_reject_truncated_packet(const char *path)
{
    struct sockaddr_un sun;
    unsigned char *packet;
    size_t packet_size = 28u + MICROX_IPC_MAX_PAYLOAD + 1u;
    int fd, result = -1;

    packet = calloc(1, packet_size);
    if (packet == NULL)
        return -1;
    packet[0] = 0x4d; packet[1] = 0x58; packet[2] = 0x50; packet[3] = 0x31;
    packet[5] = MICROX_IPC_VERSION;
    packet[7] = MICROX_IPC_F_REQUEST;
    packet[11] = 7;
    packet[19] = 99;
    packet[24] = 0; packet[25] = 1; packet[26] = 0; packet[27] = 0;
    memset(packet + 28, 'x', packet_size - 28);
    memset(&sun, 0, sizeof(sun));
    sun.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof(sun.sun_path)) {
        errno = ENAMETOOLONG;
        goto out;
    }
    memcpy(sun.sun_path, path, strlen(path) + 1);
    fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (fd < 0)
        goto out;
    if (connect(fd, (struct sockaddr *)&sun, sizeof(sun)) == 0 &&
        send(fd, packet, packet_size, 0) == (ssize_t)packet_size)
        result = 0;
    {
        int saved = errno;
        close(fd);
        errno = saved;
    }
out:
    free(packet);
    return result;
}

static int
test_reject_invalid_reply_status(uint16_t reply_type, uint32_t wire_status)
{
    char path[100];
    struct sockaddr_un sun;
    unsigned char packet[28];
    char reply[8];
    size_t reply_size = sizeof(reply);
    int listener, status, result = -1;
    pid_t child;

    (void)snprintf(path, sizeof(path), "/tmp/microx-invalid-reply-%ld.sock",
        (long)getpid());
    listener = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (listener < 0)
        return -1;
    memset(&sun, 0, sizeof(sun));
    sun.sun_family = AF_UNIX;
    memcpy(sun.sun_path, path, strlen(path) + 1);
    (void)unlink(path);
    if (bind(listener, (struct sockaddr *)&sun, sizeof(sun)) < 0 ||
        listen(listener, 1) < 0) {
        int saved = errno;
        close(listener);
        errno = saved;
        return -1;
    }
    child = fork();
    if (child < 0) {
        int saved = errno;
        close(listener);
        (void)unlink(path);
        errno = saved;
        return -1;
    }
    if (child == 0) {
        int client = accept(listener, NULL, NULL);
        ssize_t n;
        if (client < 0)
            _exit(2);
        n = recv(client, packet, sizeof(packet), 0);
        if (n != (ssize_t)sizeof(packet)) {
            close(client);
            _exit(2);
        }
        packet[6] = (unsigned char)(reply_type >> 8);
        packet[7] = (unsigned char)reply_type;
        packet[20] = (unsigned char)(wire_status >> 24);
        packet[21] = (unsigned char)(wire_status >> 16);
        packet[22] = (unsigned char)(wire_status >> 8);
        packet[23] = (unsigned char)wire_status;
        packet[24] = 0;
        packet[25] = 0;
        packet[26] = 0;
        packet[27] = 0;
        if (send(client, packet, sizeof(packet), 0) != (ssize_t)sizeof(packet)) {
            close(client);
            _exit(2);
        }
        close(client);
        close(listener);
        _exit(0);
    }
    close(listener);
    if (microx_call(path, 12, "test", 4, reply, &reply_size, 1000) < 0 &&
        errno == EPROTO)
        result = 0;
    if (waitpid(child, &status, 0) < 0 || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0)
        result = -1;
    (void)unlink(path);
    if (result < 0 && errno == 0)
        errno = EPROTO;
    return result;
}

static int
test_reject_oversized_reply(void)
{
    char path[100];
    struct sockaddr_un sun;
    unsigned char request[28];
    unsigned char *packet;
    char reply[8];
    size_t reply_size = sizeof(reply);
    size_t packet_size = 28u + MICROX_IPC_MAX_PAYLOAD + 1u;
    int listener, status, result = -1;
    pid_t child;

    (void)snprintf(path, sizeof(path), "/tmp/microx-oversized-reply-%ld.sock",
        (long)getpid());
    listener = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (listener < 0)
        return -1;
    memset(&sun, 0, sizeof(sun));
    sun.sun_family = AF_UNIX;
    memcpy(sun.sun_path, path, strlen(path) + 1);
    (void)unlink(path);
    if (bind(listener, (struct sockaddr *)&sun, sizeof(sun)) < 0 ||
        listen(listener, 1) < 0) {
        int saved = errno;
        close(listener);
        errno = saved;
        return -1;
    }
    child = fork();
    if (child < 0) {
        int saved = errno;
        close(listener);
        (void)unlink(path);
        errno = saved;
        return -1;
    }
    if (child == 0) {
        int client = accept(listener, NULL, NULL);
        ssize_t n;
        if (client < 0)
            _exit(2);
        n = recv(client, request, sizeof(request), 0);
        if (n != (ssize_t)sizeof(request))
            _exit(2);
        packet = calloc(1, packet_size);
        if (packet == NULL)
            _exit(2);
        memcpy(packet, request, sizeof(request));
        packet[6] = 0;
        packet[7] = MICROX_IPC_F_REPLY;
        packet[24] = 0;
        packet[25] = 1;
        packet[26] = 0;
        packet[27] = 1;
        memset(packet + 28, 'x', packet_size - 28);
        if (send(client, packet, packet_size, 0) != (ssize_t)packet_size)
            _exit(2);
        free(packet);
        close(client);
        close(listener);
        _exit(0);
    }
    close(listener);
    if (microx_call(path, 13, "test", 4, reply, &reply_size, 1000) < 0 &&
        errno == EMSGSIZE)
        result = 0;
    if (waitpid(child, &status, 0) < 0 || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0)
        result = -1;
    (void)unlink(path);
    if (result < 0 && errno == 0)
        errno = EMSGSIZE;
    return result;
}

static int
test_reject_nonzero_request_status(const char *path)
{
    struct sockaddr_un sun;
    unsigned char packet[28] = {
        0x4d, 0x58, 0x50, 0x31, 0x00, 0x01, 0x00, 0x01,
        0x00, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x63, 0x00, 0x00, 0x00, 0x01,
        0x00, 0x00, 0x00, 0x00
    };
    int fd, result = -1;

    memset(&sun, 0, sizeof(sun));
    sun.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof(sun.sun_path)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    memcpy(sun.sun_path, path, strlen(path) + 1);
    fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (fd < 0)
        return -1;
    if (connect(fd, (struct sockaddr *)&sun, sizeof(sun)) == 0 &&
        send(fd, packet, sizeof(packet), 0) == (ssize_t)sizeof(packet))
        result = 0;
    {
        int saved = errno;
        close(fd);
        errno = saved;
    }
    return result;
}

static int
test_reject_foreign_client_uid(void)
{
    char path[128];
    struct sockaddr_un address;
    unsigned char request[28] = {
        0x4d, 0x58, 0x50, 0x31, 0x00, 0x01, 0x00, 0x01,
        0x00, 0x00, 0x00, 0x14, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00
    };
    struct pollfd ready;
    pid_t server, client;
    int status, fd, result = -1, i;

    if (geteuid() != 0)
        return 0;
    (void)snprintf(path, sizeof(path), "/tmp/microx-foreign-client-%ld.sock",
        (long)getpid());
    (void)unlink(path);
    server = fork();
    if (server < 0)
        return -1;
    if (server == 0)
        _exit(microx_service_serve(path, 20, echo_handler, NULL) == 0 ? 0 : 1);

    for (i = 0; i < 200 && access(path, F_OK) < 0; i++) {
        struct timespec pause = { .tv_sec = 0, .tv_nsec = 10000000L };
        (void)nanosleep(&pause, NULL);
    }
    if (access(path, F_OK) < 0 || chmod(path, 0666) < 0)
        goto out_server;

    client = fork();
    if (client < 0)
        goto out_server;
    if (client == 0) {
        ssize_t received;

        (void)signal(SIGPIPE, SIG_IGN);
        if (setgid((gid_t)65534) < 0 || setuid((uid_t)65534) < 0)
            _exit(2);
        memset(&address, 0, sizeof(address));
        address.sun_family = AF_UNIX;
        memcpy(address.sun_path, path, strlen(path) + 1);
        for (i = 0; i < 200; i++) {
            fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
            if (fd < 0)
                _exit(3);
            if (connect(fd, (struct sockaddr *)&address, sizeof(address)) == 0)
                break;
            status = errno;
            close(fd);
            if (status != ECONNREFUSED && status != ENOENT)
                _exit(4);
            {
                struct timespec pause = {
                    .tv_sec = 0, .tv_nsec = 10000000L
                };
                (void)nanosleep(&pause, NULL);
            }
        }
        if (i == 200 ||
            send(fd, request, sizeof(request), 0) != (ssize_t)sizeof(request)) {
            if (i != 200)
                close(fd);
            _exit(5);
        }
        ready.fd = fd;
        ready.events = POLLIN;
        ready.revents = 0;
        if (poll(&ready, 1, 2000) <= 0) {
            close(fd);
            _exit(5);
        }
        received = recv(fd, request, sizeof(request), 0);
        close(fd);
        _exit(received == 0 ? 0 : 6);
    }
    if (waitpid(client, &status, 0) == client && WIFEXITED(status) &&
        WEXITSTATUS(status) == 0)
        result = 0;
out_server:
    (void)kill(server, SIGTERM);
    while (waitpid(server, &status, 0) < 0 && errno == EINTR)
        ;
    (void)unlink(path);
    if (result != 0)
        errno = EPROTO;
    return result;
}

static int
test_reject_foreign_server_uid(void)
{
    char path[128];
    pid_t child;
    int status, i, result = -1;

    if (geteuid() != 0)
        return (0);
    (void)snprintf(path, sizeof(path), "/tmp/microx-foreign-%ld.sock",
        (long)getpid());
    (void)unlink(path);
    child = fork();
    if (child < 0)
        return (-1);
    if (child == 0) {
        if (setgid((gid_t)65534) < 0 || setuid((uid_t)65534) < 0)
            _exit(2);
        _exit(microx_service_serve(path, 19, echo_handler, NULL) == 0 ?
            0 : 1);
    }
    for (i = 0; i < 200; i++) {
        char reply[8];
        size_t reply_size = sizeof(reply);

        if (microx_call(path, 19, "probe", 5, reply, &reply_size, 100) < 0) {
            if (errno == EACCES) {
                result = 0;
                break;
            }
            if (errno != ENOENT && errno != ECONNREFUSED &&
                errno != ETIMEDOUT)
                break;
        }
        {
            struct timespec pause = { .tv_sec = 0, .tv_nsec = 10000000L };
            (void)nanosleep(&pause, NULL);
        }
    }
    (void)kill(child, SIGTERM);
    while (waitpid(child, &status, 0) < 0 && errno == EINTR)
        ;
    (void)unlink(path);
    if (result != 0) {
        errno = EPROTO;
        return (-1);
    }
    return (0);
}

static int
test_reject_writable_socket_directory(void)
{
    char directory[] = "/tmp/microx-unsafe-XXXXXX";
    char socket_path[160];
    int result, saved;

    if (mkdtemp(directory) == NULL)
        return -1;
    if (chmod(directory, 0770) < 0) {
        saved = errno;
        (void)rmdir(directory);
        errno = saved;
        return -1;
    }
    (void)snprintf(socket_path, sizeof(socket_path), "%s/service.sock",
        directory);
    result = microx_service_serve(socket_path, 10, echo_handler, NULL);
    saved = errno;
    if (result == 0 || saved != EACCES) {
        fprintf(stderr, "service socket-parent check: result=%d errno=%d (expected EACCES)\n",
            result, saved);
        (void)rmdir(directory);
        errno = EPROTO;
        return -1;
    }
    {
        struct microx_service_spec spec = {
            .name = "unsafe-directory",
            .socket_path = socket_path,
            .program = "/microx-test-program-must-not-start",
            .endpoint = 11,
            .max_restarts = 1
        };
        result = microx_supervisor_run(&spec, 1);
        saved = errno;
    }
    (void)rmdir(directory);
    if (result == 0 || (saved != EACCES && saved != EPERM)) {
        fprintf(stderr, "supervisor socket-parent check: result=%d errno=%d (expected permission denial)\n",
            result, saved);
        errno = EPROTO;
        return -1;
    }
    {
        char target[] = "/tmp/microx-target-XXXXXX";
        char alias[128];

        if (mkdtemp(target) == NULL)
            return -1;
        (void)snprintf(alias, sizeof(alias), "%s-link-%ld",
            target, (long)getpid());
        if (symlink(target, alias) < 0) {
            saved = errno;
            (void)rmdir(target);
            errno = saved;
            return -1;
        }
        (void)snprintf(socket_path, sizeof(socket_path),
            "%s/service.sock", alias);
        result = microx_service_serve(socket_path, 12,
            echo_handler, NULL);
        saved = errno;
        (void)unlink(alias);
        (void)rmdir(target);
        if (result == 0 || (saved != ELOOP && saved != ENOTDIR &&
            saved != EMLINK)) {
            errno = EPROTO;
            return -1;
        }
    }
    return 0;
}

static int
wait_for_signal(const char *path)
{
    char pid_text[32], temporary[PATH_MAX];
    int fd, length, saved;

    length = snprintf(temporary, sizeof(temporary), "%s.%ld.tmp",
        path, (long)getpid());
    if (length <= 0 || (size_t)length >= sizeof(temporary))
        return 2;
    fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0)
        return 2;
    length = snprintf(pid_text, sizeof(pid_text), "%ld", (long)getpid());
    if (length <= 0 || (size_t)length >= sizeof(pid_text) ||
        write(fd, pid_text, (size_t)length) != length || close(fd) < 0 ||
        rename(temporary, path) < 0) {
        saved = errno;
        (void)close(fd);
        (void)unlink(temporary);
        errno = saved;
        return 2;
    }
    for (;;)
        (void)pause();
}

static int
wait_child_bounded(pid_t child, int *status)
{
    struct timespec pause_time = { .tv_sec = 0, .tv_nsec = 10000000L };
    unsigned i;
    pid_t result;

    for (i = 0; i < 200; i++) {
        result = waitpid(child, status, WNOHANG);
        if (result == child)
            return 0;
        if (result < 0 && errno != EINTR)
            return -1;
        (void)nanosleep(&pause_time, NULL);
    }
    errno = ETIMEDOUT;
    return -1;
}

static int
test_service_unblocks_shutdown(void)
{
    char path[128];
    struct stat st;
    pid_t service;
    int status;
    unsigned i;
    struct timespec pause_time = { .tv_sec = 0, .tv_nsec = 10000000L };

    (void)snprintf(path, sizeof(path), "/tmp/microx-service-mask-%ld.sock",
        (long)getpid());
    (void)unlink(path);
    service = fork();
    if (service < 0)
        return -1;
    if (service == 0) {
        sigset_t blocked;

        sigemptyset(&blocked);
        sigaddset(&blocked, SIGTERM);
        if (sigprocmask(SIG_BLOCK, &blocked, NULL) < 0)
            _exit(2);
        _exit(microx_service_serve(path, 102, echo_handler, NULL) == 0 ?
            0 : 1);
    }
    for (i = 0; i < 200; i++) {
        if (lstat(path, &st) == 0 && S_ISSOCK(st.st_mode))
            break;
        (void)nanosleep(&pause_time, NULL);
    }
    if (i == 200 || kill(service, SIGTERM) < 0 ||
        wait_child_bounded(service, &status) < 0) {
        int saved = errno;

        (void)kill(service, SIGKILL);
        (void)waitpid(service, NULL, 0);
        (void)unlink(path);
        errno = saved == 0 ? ETIMEDOUT : saved;
        return -1;
    }
    (void)unlink(path);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        errno = ECHILD;
        return -1;
    }
    return 0;
}

static int
test_supervisor_unblocks_shutdown(const char *self)
{
    char executable[PATH_MAX], marker[128], socket_path[128];
    char pid_text[32] = {0};
    char *child_argv[4];
    struct microx_service_spec spec;
    pid_t supervisor, service_pid;
    int fd, status;
    ssize_t length;
    unsigned i;
    struct timespec pause_time = { .tv_sec = 0, .tv_nsec = 10000000L };

    if (realpath(self, executable) == NULL)
        return -1;
    (void)snprintf(marker, sizeof(marker), "/tmp/microx-supervisor-mask-%ld.txt",
        (long)getpid());
    (void)snprintf(socket_path, sizeof(socket_path),
        "/tmp/microx-supervisor-mask-%ld.sock", (long)getpid());
    (void)unlink(marker);
    (void)unlink(socket_path);
    child_argv[0] = executable;
    child_argv[1] = "--wait-for-signal";
    child_argv[2] = marker;
    child_argv[3] = NULL;
    memset(&spec, 0, sizeof(spec));
    spec.name = "supervisor-signal-mask";
    spec.socket_path = socket_path;
    spec.program = executable;
    spec.argv = child_argv;
    spec.endpoint = 103;

    supervisor = fork();
    if (supervisor < 0)
        return -1;
    if (supervisor == 0) {
        sigset_t blocked;

        sigemptyset(&blocked);
        sigaddset(&blocked, SIGTERM);
        if (sigprocmask(SIG_BLOCK, &blocked, NULL) < 0)
            _exit(2);
        _exit(microx_supervisor_run(&spec, 1) == 0 ? 0 : 1);
    }
    for (i = 0; i < 200; i++) {
        if (access(marker, F_OK) == 0)
            break;
        (void)nanosleep(&pause_time, NULL);
    }
    if (i == 200) {
        (void)kill(supervisor, SIGKILL);
        (void)waitpid(supervisor, NULL, 0);
        (void)unlink(marker);
        errno = ETIMEDOUT;
        return -1;
    }
    fd = open(marker, O_RDONLY);
    if (fd < 0) {
        (void)kill(supervisor, SIGKILL);
        (void)waitpid(supervisor, NULL, 0);
        (void)unlink(marker);
        return -1;
    }
    length = read(fd, pid_text, sizeof(pid_text) - 1);
    (void)close(fd);
    {
        char *end;
        long parsed;

        errno = 0;
        parsed = length > 0 ? strtol(pid_text, &end, 10) : -1;
        if (length <= 0 || errno != 0 || end == pid_text || *end != '\0' ||
            parsed <= 1 || parsed > INT_MAX)
            parsed = -1;
        service_pid = (pid_t)parsed;
    }
    if (service_pid <= 1 || kill(supervisor, SIGTERM) < 0 ||
        wait_child_bounded(supervisor, &status) < 0) {
        int saved = errno;

        if (service_pid > 1)
            (void)kill(-service_pid, SIGKILL);
        (void)kill(supervisor, SIGKILL);
        (void)waitpid(supervisor, NULL, 0);
        (void)unlink(marker);
        (void)unlink(socket_path);
        errno = saved == 0 ? ETIMEDOUT : saved;
        return -1;
    }
    (void)unlink(marker);
    (void)unlink(socket_path);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        errno = ECHILD;
        return -1;
    }
    return 0;
}

static int
test_supervisor_pending_shutdown(const char *self)
{
    char executable[PATH_MAX], marker[128], socket_path[128];
    char *child_argv[4];
    struct microx_service_spec spec;
    pid_t supervisor;
    int status;

    if (realpath(self, executable) == NULL)
        return -1;
    (void)snprintf(marker, sizeof(marker), "/tmp/microx-pending-stop-%ld.txt",
        (long)getpid());
    (void)snprintf(socket_path, sizeof(socket_path),
        "/tmp/microx-pending-stop-%ld.sock", (long)getpid());
    (void)unlink(marker);
    (void)unlink(socket_path);
    child_argv[0] = executable;
    child_argv[1] = "--wait-for-signal";
    child_argv[2] = marker;
    child_argv[3] = NULL;
    memset(&spec, 0, sizeof(spec));
    spec.name = "supervisor-pending-stop";
    spec.socket_path = socket_path;
    spec.program = executable;
    spec.argv = child_argv;
    spec.endpoint = 104;

    supervisor = fork();
    if (supervisor < 0)
        return -1;
    if (supervisor == 0) {
        sigset_t blocked;

        sigemptyset(&blocked);
        sigaddset(&blocked, SIGTERM);
        if (sigprocmask(SIG_BLOCK, &blocked, NULL) < 0 ||
            kill(getpid(), SIGTERM) < 0)
            _exit(2);
        _exit(microx_supervisor_run(&spec, 1) == 0 ? 0 : 1);
    }
    if (wait_child_bounded(supervisor, &status) < 0) {
        int saved = errno;

        (void)kill(supervisor, SIGKILL);
        (void)waitpid(supervisor, NULL, 0);
        (void)unlink(marker);
        (void)unlink(socket_path);
        errno = saved;
        return -1;
    }
    if (access(marker, F_OK) == 0) {
        (void)unlink(marker);
        (void)unlink(socket_path);
        errno = EBUSY;
        return -1;
    }
    (void)unlink(socket_path);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        errno = ECHILD;
        return -1;
    }
    return 0;
}

static int
report_signal_mask(const char *path)
{
    sigset_t current;
    const char *value;
    int fd;
    ssize_t length;

    if (sigprocmask(SIG_SETMASK, NULL, &current) < 0)
        return 2;
    value = sigismember(&current, SIGUSR1) == 1 ? "blocked" : "clear";
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return 2;
    length = write(fd, value, strlen(value));
    (void)close(fd);
    return length == (ssize_t)strlen(value) ? 0 : 2;
}

static int
test_child_signal_mask(const char *self)
{
    char executable[PATH_MAX], path[128], result[16] = {0};
    char *child_argv[4];
    struct microx_service_spec spec;
    pid_t supervisor;
    int status, fd;
    ssize_t length;

    if (realpath(self, executable) == NULL)
        return -1;
    (void)snprintf(path, sizeof(path), "/tmp/microx-signal-mask-%ld.txt",
        (long)getpid());
    (void)unlink(path);
    child_argv[0] = executable;
    child_argv[1] = "--report-signal-mask";
    child_argv[2] = path;
    child_argv[3] = NULL;
    memset(&spec, 0, sizeof(spec));
    spec.name = "signal-mask-probe";
    spec.socket_path = "/tmp/microx-signal-mask-probe.sock";
    spec.program = executable;
    spec.argv = child_argv;
    spec.endpoint = 101;
    spec.restart_delay_ms = 1;
    spec.max_restarts = 1;

    supervisor = fork();
    if (supervisor < 0)
        return -1;
    if (supervisor == 0) {
        sigset_t blocked;

        sigemptyset(&blocked);
        sigaddset(&blocked, SIGUSR1);
        if (sigprocmask(SIG_BLOCK, &blocked, NULL) < 0)
            _exit(2);
        _exit(microx_supervisor_run(&spec, 1) < 0 && errno == ELOOP ?
            0 : 1);
    }
    if (waitpid(supervisor, &status, 0) < 0 || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0) {
        (void)unlink(path);
        errno = ECHILD;
        return -1;
    }
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        (void)unlink(path);
        return -1;
    }
    length = read(fd, result, sizeof(result) - 1);
    (void)close(fd);
    (void)unlink(path);
    (void)unlink(spec.socket_path);
    if (length != 5 || memcmp(result, "clear", 5) != 0) {
        errno = EPROTO;
        return -1;
    }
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
    if (argc == 3 && strcmp(argv[1], "--wait-for-signal") == 0) return wait_for_signal(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--report-signal-mask") == 0) return report_signal_mask(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--report-groups") == 0) return report_supplementary_groups(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--crash") == 0) return crash_once(argv[2]);
    if (argc > 1 && strcmp(argv[1], "--serve-fault") == 0) return serve_mode(argc, argv, 1);
    if (argc > 1 && strcmp(argv[1], "--serve-echo") == 0) return serve_mode(argc, argv, 0);
    unlink(path);
    reply_size = sizeof(reply);
    if (microx_call("relative-microx.sock", 7, payload, sizeof(payload),
        reply, &reply_size, 10) == 0 || errno != EINVAL) {
        fprintf(stderr, "IPC client accepted a relative socket path\\n");
        return 1;
    }
    if (microx_service_serve("relative-microx.sock", 13,
        echo_handler, NULL) == 0 || errno != EINVAL) {
        fprintf(stderr, "IPC server accepted a relative socket path\\n");
        return 1;
    }
    if (microx_call("/tmp/../tmp/microx-invalid.sock", 7, payload,
        sizeof(payload), reply, &reply_size, 10) == 0 || errno != EINVAL) {
        fprintf(stderr, "IPC client accepted a non-canonical socket path\\n");
        return 1;
    }
    if (test_reject_writable_socket_directory() < 0) {
        perror("writable socket directory was not rejected");
        return 1;
    }
    if (test_reject_foreign_server_uid() < 0) {
        perror("foreign MicroX server UID was accepted");
        return 1;
    }
    if (test_reject_foreign_client_uid() < 0) {
        perror("foreign MicroX client UID was accepted");
        return 1;
    }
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
    if (test_reject_truncated_packet(path) < 0) {
        perror("send oversized seqpacket");
        kill(child, SIGTERM);
        waitpid(child, NULL, 0);
        return 1;
    }
    reply_size = sizeof(reply);
    if (microx_call(path, 7, payload, sizeof(payload), reply, &reply_size, 500) < 0 ||
        reply_size != sizeof(payload) || memcmp(reply, payload, sizeof(payload)) != 0) {
        fprintf(stderr, "service did not recover after a truncated IPC packet\n");
        kill(child, SIGTERM);
        waitpid(child, NULL, 0);
        return 1;
    }
    if (test_reject_invalid_reply_status(MICROX_IPC_F_REPLY, 1) < 0 ||
        test_reject_invalid_reply_status(MICROX_IPC_F_ERROR, 0) < 0) {
        perror("invalid IPC reply status was accepted");
        kill(child, SIGTERM);
        waitpid(child, NULL, 0);
        return 1;
    }
    if (test_reject_oversized_reply() < 0) {
        perror("oversized IPC reply was accepted");
        kill(child, SIGTERM);
        waitpid(child, NULL, 0);
        return 1;
    }
    if (test_reject_nonzero_request_status(path) < 0) {
        perror("send invalid request status");
        kill(child, SIGTERM);
        waitpid(child, NULL, 0);
        return 1;
    }
    reply_size = sizeof(reply);
    if (microx_call(path, 7, payload, sizeof(payload), reply, &reply_size, 500) < 0 ||
        reply_size != sizeof(payload) || memcmp(reply, payload, sizeof(payload)) != 0) {
        fprintf(stderr, "service did not recover after invalid request status\n");
        kill(child, SIGTERM);
        waitpid(child, NULL, 0);
        return 1;
    }
    {
        struct stat socket_st;
        int replacement;

        if (lstat(path, &socket_st) < 0 || !S_ISSOCK(socket_st.st_mode) ||
            (socket_st.st_mode & 0777) != MICROX_IPC_DEFAULT_MODE) {
            fprintf(stderr, "service socket has unexpected type or permissions\n");
            kill(child, SIGTERM);
            waitpid(child, NULL, 0);
            return 1;
        }
        /*
         * Same-UID replacement simulates a path change after bind. The
         * service must not unlink a different inode during shutdown.
         */
        if (unlink(path) < 0) {
            perror("unlink bound socket for replacement test");
            kill(child, SIGTERM);
            waitpid(child, NULL, 0);
            return 1;
        }
        replacement = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (replacement < 0) {
            perror("create replacement socket path");
            kill(child, SIGTERM);
            waitpid(child, NULL, 0);
            return 1;
        }
        close(replacement);
    }
    kill(child, SIGTERM);
    if (waitpid(child, &status, 0) < 0 || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0) {
        fprintf(stderr, "service did not shut down cleanly\n");
        return 1;
    }
    {
        struct stat replacement_st;
        if (lstat(path, &replacement_st) < 0 ||
            !S_ISREG(replacement_st.st_mode)) {
            fprintf(stderr, "service shutdown removed a replacement path\n");
            return 1;
        }
        unlink(path);
    }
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
        struct microx_service_spec ambiguous = {
            .name = "ambiguous-socket-path",
            .socket_path = "/tmp/../tmp/microx-ambiguous.sock",
            .program = argv[0],
            .endpoint = 10
        };

        if (microx_supervisor_run(&ambiguous, 1) == 0 || errno != EINVAL) {
            fprintf(stderr, "supervisor accepted a socket path containing dot-dot\n");
            return 1;
        }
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
        duplicate[0].drop_privileges = 1;
        if (geteuid() != 0) {
            duplicate[0].run_uid = 1;
            duplicate[0].run_gid = 1;
            if (microx_supervisor_run(duplicate, 1) == 0 || errno != EPERM) {
                fprintf(stderr, "unprivileged supervisor accepted UID/GID drop\n");
                return 1;
            }
        } else if (microx_supervisor_run(duplicate, 1) == 0 || errno != EINVAL) {
            fprintf(stderr, "supervisor accepted root as an isolated service identity\n");
            return 1;
        }
    }
    if (geteuid() == 0) {
        char marker[128], socket_path[160], group_count[16] = {0};
        char bad_parent[128], bad_socket[160];
        char *group_argv[4];
        struct microx_service_spec group_spec, bad_parent_spec;
        pid_t probe, group_supervisor;
        int probe_status, group_status, fd;

        (void)snprintf(bad_parent, sizeof(bad_parent),
            "/tmp/microx-root-parent-%ld", (long)getpid());
        (void)snprintf(bad_socket, sizeof(bad_socket), "%s/service.sock",
            bad_parent);
        if (mkdir(bad_parent, 0700) < 0) {
            perror("create root-owned socket parent");
            return 1;
        }
        memset(&bad_parent_spec, 0, sizeof(bad_parent_spec));
        bad_parent_spec.name = "wrong-socket-owner";
        bad_parent_spec.socket_path = bad_socket;
        bad_parent_spec.program = "/bin/true";
        bad_parent_spec.endpoint = 90;
        bad_parent_spec.drop_privileges = 1;
        bad_parent_spec.run_uid = 1;
        bad_parent_spec.run_gid = 1;
        if (microx_supervisor_run(&bad_parent_spec, 1) == 0 ||
            errno != EACCES) {
            (void)rmdir(bad_parent);
            fprintf(stderr, "supervisor accepted a root-owned private socket directory for a dropped service\n");
            return 1;
        }
        (void)rmdir(bad_parent);

        probe = fork();
        if (probe < 0) {
            perror("fork privilege-drop probe");
            return 1;
        }
        if (probe == 0) {
            if (setgroups(0, NULL) < 0 || setgid(1) < 0 ||
                setuid(1) < 0 || access(argv[0], X_OK) < 0)
                _exit(1);
            _exit(0);
        }
        if (waitpid(probe, &probe_status, 0) < 0) {
            perror("wait privilege-drop probe");
            return 1;
        }
        if (WIFEXITED(probe_status) && WEXITSTATUS(probe_status) == 0) {
            (void)snprintf(marker, sizeof(marker),
                "/tmp/microx-groups-%ld.txt", (long)getpid());
            (void)snprintf(socket_path, sizeof(socket_path),
                "/tmp/microx-groups-%ld.sock", (long)getpid());
            (void)unlink(marker);
            (void)unlink(socket_path);
            group_argv[0] = argv[0];
            group_argv[1] = "--report-groups";
            group_argv[2] = marker;
            group_argv[3] = NULL;
            memset(&group_spec, 0, sizeof(group_spec));
            group_spec.name = "supplementary-groups";
            group_spec.socket_path = socket_path;
            group_spec.program = argv[0];
            group_spec.argv = group_argv;
            group_spec.endpoint = 91;
            group_spec.restart_delay_ms = 10;
            group_spec.max_restarts = 1;
            group_spec.drop_privileges = 1;
            group_spec.run_uid = 1;
            group_spec.run_gid = 1;
            if (setenv("MICROX_TEST_SECRET", "must-not-leak", 1) < 0) {
                perror("set environment isolation sentinel");
                return 1;
            }
            group_supervisor = fork();
            if (group_supervisor < 0) {
                perror("fork group supervisor");
                return 1;
            }
            if (group_supervisor == 0) {
                gid_t inherited_group = 0;

                if (setgroups(1, &inherited_group) < 0)
                    _exit(2);
                _exit(microx_supervisor_run(&group_spec, 1) < 0 ? 0 : 1);
            }
            if (waitpid(group_supervisor, &group_status, 0) < 0 ||
                !WIFEXITED(group_status) || WEXITSTATUS(group_status) != 0) {
                fprintf(stderr, "credential-isolation supervisor test failed\n");
                return 1;
            }
            (void)unsetenv("MICROX_TEST_SECRET");
            fd = open(marker, O_RDONLY);
            if (fd < 0 || read(fd, group_count, sizeof(group_count) - 1) <= 0) {
                if (fd >= 0)
                    close(fd);
                perror("read supplementary group report");
                return 1;
            }
            close(fd);
            (void)unlink(marker);
            if (strcmp(group_count, "0:clean") != 0) {
                fprintf(stderr, "service inherited credentials or environment: %s",
                    group_count);
                return 1;
            }
        }
    }
    if (test_child_signal_mask(argv[0]) < 0) { perror("service child signal mask isolation"); return 1; }
    if (test_service_unblocks_shutdown() < 0) { perror("service shutdown signal mask isolation"); return 1; }
    if (test_supervisor_unblocks_shutdown(argv[0]) < 0) { perror("supervisor shutdown signal mask isolation"); return 1; }
    if (test_supervisor_pending_shutdown(argv[0]) < 0) { perror("supervisor pending shutdown signal"); return 1; }
    if (test_exec_failure_isolation(argv[0]) < 0) { perror("service exec failure isolation"); return 1; }
    if (test_service_crash_isolation(argv[0]) < 0) { perror("service crash isolation"); return 1; }
    puts("microx IPC transport and supervisor crash-isolation tests passed");
    return 0;
}
