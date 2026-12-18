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
#define _GNU_SOURCE
#define _DEFAULT_SOURCE
#if !defined(__FreeBSD__)
#define _POSIX_C_SOURCE 200809L
#endif
#include "microx_service.h"
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#if defined(__FreeBSD__)
#include <sys/ucred.h>
#endif
#include <syslog.h>
#include <sys/uio.h>
#if defined(__linux__)
#include <sys/syscall.h>
#endif
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#ifndef MSG_DONTWAIT
#ifdef MSG_NBIO
#define MSG_DONTWAIT MSG_NBIO
#else
#define MSG_DONTWAIT 0
#endif
#endif
#ifndef S_ISVTX
#define S_ISVTX S_ISTXT
#endif

#define MX_MAGIC 0x4d585031u
#define MX_WIRE_HEADER 28u
#define MX_BACKLOG 16
#define MX_MAX_SERVICES 64

static volatile sig_atomic_t supervisor_stop;
static volatile sig_atomic_t service_stop;
static void stop_handler(int signo) { (void)signo; supervisor_stop = 1; }
static void service_stop_handler(int signo) { (void)signo; service_stop = 1; }
static void put16(unsigned char *p, uint16_t v) { p[0]=(unsigned char)(v>>8); p[1]=(unsigned char)v; }
static void put32(unsigned char *p, uint32_t v) { p[0]=(unsigned char)(v>>24); p[1]=(unsigned char)(v>>16); p[2]=(unsigned char)(v>>8); p[3]=(unsigned char)v; }
static void put64(unsigned char *p, uint64_t v) { put32(p,(uint32_t)(v>>32)); put32(p+4,(uint32_t)v); }
static uint16_t get16(const unsigned char *p) { return (uint16_t)(((uint16_t)p[0]<<8)|p[1]); }
static uint32_t get32(const unsigned char *p) { return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3]; }
static uint64_t get64(const unsigned char *p) { return ((uint64_t)get32(p)<<32)|get32(p+4); }

/*
 * AF_UNIX sockets are pathname objects. Refuse writable parent directories
 * unless they are root-owned sticky directories (for example /tmp), so an
 * unrelated UID cannot replace the socket between bind/chmod/cleanup.
 */
static int
validate_socket_parent(const char *path)
{
    const char *slash;
    char *parent, *component, *saveptr = NULL;
    size_t length;
    struct stat st;
    int fd, next, saved, absolute;

    slash = strrchr(path, '/');
    if (slash == NULL) {
        parent = strdup(".");
    } else if (slash == path) {
        parent = strdup("/");
    } else {
        length = (size_t)(slash - path);
        parent = malloc(length + 1);
        if (parent != NULL) {
            memcpy(parent, path, length);
            parent[length] = '\0';
        }
    }
    if (parent == NULL)
        return -1;

    absolute = parent[0] == '/';
    fd = open(absolute ? "/" : ".",
        O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) {
        saved = errno;
        free(parent);
        errno = saved;
        return -1;
    }
    if (fstat(fd, &st) < 0)
        goto fail;
    if ((st.st_mode & (S_IWGRP | S_IWOTH)) != 0 &&
        !((st.st_mode & S_ISVTX) != 0 && st.st_uid == 0)) {
        errno = EACCES;
        goto fail;
    }

    component = strtok_r(parent, "/", &saveptr);
    while (component != NULL) {
        if (strcmp(component, ".") != 0 && component[0] != '\0') {
            next = openat(fd, component,
                O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
            if (next < 0)
                goto fail;
            if (fstat(next, &st) < 0) {
                saved = errno;
                close(next);
                errno = saved;
                goto fail;
            }
            if ((st.st_mode & (S_IWGRP | S_IWOTH)) != 0 &&
                !((st.st_mode & S_ISVTX) != 0 && st.st_uid == 0)) {
                close(next);
                errno = EACCES;
                goto fail;
            }
            close(fd);
            fd = next;
        }
        component = strtok_r(NULL, "/", &saveptr);
    }

    close(fd);
    free(parent);
    return 0;

fail:
    saved = errno;
    close(fd);
    free(parent);
    errno = saved;
    return -1;
}

/*
 * The supervisor validates the final directory against the credentials the
 * child will actually use.  A private service directory must be owned by
 * that UID/GID and grant owner write/search access.  Root-owned sticky
 * directories such as /tmp are the deliberate shared-directory exception.
 */
static int
valid_absolute_socket_path(const char *path)
{
    const char *component, *end;

    if (path == NULL || path[0] != '/' || path[1] == '\0')
        return 0;
    component = path + 1;
    for (;;) {
        end = strchr(component, '/');
        if (end == NULL)
            end = component + strlen(component);
        if (end == component ||
            (end - component == 1 && component[0] == '.') ||
            (end - component == 2 && component[0] == '.' &&
            component[1] == '.'))
            return 0;
        if (*end == '\0')
            return 1;
        component = end + 1;
    }
}

static int
validate_service_socket_parent(const struct microx_service_spec *spec)
{
    const char *slash;
    char *parent;
    size_t length;
    struct stat st;
    uid_t owner;
    gid_t group;

    if (validate_socket_parent(spec->socket_path) < 0)
        return -1;
    slash = strrchr(spec->socket_path, '/');
    if (slash == NULL) {
        parent = strdup(".");
    } else if (slash == spec->socket_path) {
        parent = strdup("/");
    } else {
        length = (size_t)(slash - spec->socket_path);
        parent = malloc(length + 1);
        if (parent != NULL) {
            memcpy(parent, spec->socket_path, length);
            parent[length] = '\0';
        }
    }
    if (parent == NULL)
        return -1;
    if (lstat(parent, &st) < 0) {
        int saved = errno;

        free(parent);
        errno = saved;
        return -1;
    }
    free(parent);
    if (!S_ISDIR(st.st_mode)) {
        errno = ENOTDIR;
        return -1;
    }
    if ((st.st_mode & S_ISVTX) != 0 && st.st_uid == 0)
        return 0;

    owner = spec->drop_privileges ? spec->run_uid : geteuid();
    group = spec->drop_privileges ? spec->run_gid : getegid();
    if (st.st_uid != owner || st.st_gid != group ||
        (st.st_mode & (S_IWUSR | S_IXUSR)) !=
        (S_IWUSR | S_IXUSR)) {
        errno = EACCES;
        return -1;
    }
    return 0;
}

static void
unlink_bound_socket(const char *path, const struct stat *bound)
{
    struct stat current;

    if (bound != NULL && lstat(path, &current) == 0 &&
        S_ISSOCK(current.st_mode) && current.st_uid == geteuid() &&
        current.st_dev == bound->st_dev && current.st_ino == bound->st_ino)
        (void)unlink(path);
}

static int
set_cloexec(int fd)
{
    int flags;

    flags = fcntl(fd, F_GETFD);
    if (flags < 0)
        return -1;
    return fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
}

static int
set_nosigpipe(int fd)
{
#ifdef SO_NOSIGPIPE
    int enabled = 1;
    return setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &enabled,
        sizeof(enabled));
#else
    (void)fd;
    return 0;
#endif
}

static int
set_socket_buffers(int fd)
{
    int size = (int)(2u * (MX_WIRE_HEADER + MICROX_IPC_MAX_PAYLOAD));

    if (setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &size, sizeof(size)) < 0 ||
        setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &size, sizeof(size)) < 0)
        return -1;
    return 0;
}

static int
make_address(const char *path, struct sockaddr_un *sun, socklen_t *len)
{
    size_t n;
    if (sun == NULL || len == NULL || !valid_absolute_socket_path(path)) {
        errno = EINVAL;
        return -1;
    }
    n = strlen(path);
    if (n == 0 || n >= sizeof(sun->sun_path)) { errno = ENAMETOOLONG; return -1; }
    memset(sun, 0, sizeof(*sun));
    sun->sun_family = AF_UNIX;
    memcpy(sun->sun_path, path, n + 1);
    *len = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + n + 1);
    return 0;
}

static int
wait_fd(int fd, short events, int timeout_ms)
{
    struct pollfd pfd;
    struct timespec start, now;
    int r, remaining = timeout_ms;

    if (timeout_ms >= 0 && clock_gettime(CLOCK_MONOTONIC, &start) < 0)
        return -1;
    pfd.fd = fd;
    pfd.events = events;
    for (;;) {
        pfd.revents = 0;
        r = poll(&pfd, 1, remaining);
        if (r >= 0 || errno != EINTR)
            break;
        if (supervisor_stop || service_stop)
            return -1;
        if (timeout_ms < 0)
            continue;
        if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
            return -1;
        {
            int64_t elapsed_ns =
                (int64_t)(now.tv_sec - start.tv_sec) * 1000000000LL +
                (int64_t)(now.tv_nsec - start.tv_nsec);
            int64_t elapsed_ms = (elapsed_ns + 999999LL) / 1000000LL;
            if (elapsed_ms >= timeout_ms) {
                errno = ETIMEDOUT;
                return -1;
            }
            remaining = timeout_ms - (int)elapsed_ms;
        }
    }
    if (r == 0) { errno = ETIMEDOUT; return -1; }
    if (r < 0) return -1;
    if (pfd.revents & events) return 0;
    if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) { errno = ECONNRESET; return -1; }
    errno = EIO; return -1;
}

static int
remaining_timeout(const struct timespec *start, int timeout_ms, int *remaining)
{
    struct timespec now;
    int64_t elapsed_ns, elapsed_ms;

    if (timeout_ms == 0) {
        *remaining = 0;
        return 0;
    }
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
        return -1;
    elapsed_ns = (int64_t)(now.tv_sec - start->tv_sec) * 1000000000LL +
        (int64_t)(now.tv_nsec - start->tv_nsec);
    elapsed_ms = (elapsed_ns + 999999LL) / 1000000LL;
    if (elapsed_ms >= timeout_ms) {
        errno = ETIMEDOUT;
        return -1;
    }
    *remaining = timeout_ms - (int)elapsed_ms;
    return 0;
}

static int
send_packet(int fd, uint16_t type, uint32_t endpoint, uint64_t id,
    int32_t status, const void *payload, size_t size, int timeout_ms)
{
    unsigned char *packet;
    struct timespec start;
    ssize_t n;
    int remaining;

    if (size > MICROX_IPC_MAX_PAYLOAD || (size && payload == NULL)) {
        errno = EMSGSIZE;
        return -1;
    }
    if (timeout_ms < 0) {
        errno = EINVAL;
        return -1;
    }
    packet = malloc(MX_WIRE_HEADER + size);
    if (packet == NULL)
        return -1;
    put32(packet, MX_MAGIC);
    put16(packet + 4, MICROX_IPC_VERSION);
    put16(packet + 6, type);
    put32(packet + 8, endpoint);
    put64(packet + 12, id);
    put32(packet + 20, (uint32_t)status);
    put32(packet + 24, (uint32_t)size);
    if (size)
        memcpy(packet + MX_WIRE_HEADER, payload, size);

    if (clock_gettime(CLOCK_MONOTONIC, &start) < 0) {
        free(packet);
        return -1;
    }
    for (;;) {
        n = send(fd, packet, MX_WIRE_HEADER + size,
            MSG_NOSIGNAL | MSG_DONTWAIT);
        if (n >= 0)
            break;
        if (errno == EINTR) {
            if (supervisor_stop || service_stop) {
                free(packet);
                return -1;
            }
            continue;
        }
        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            free(packet);
            return -1;
        }
        if (remaining_timeout(&start, timeout_ms, &remaining) < 0 ||
            wait_fd(fd, POLLOUT, remaining) < 0) {
            free(packet);
            return -1;
        }
    }
    free(packet);
    if ((size_t)n != MX_WIRE_HEADER + size) {
        errno = EIO;
        return -1;
    }
    return 0;
}

static int
recv_packet(int fd, uint16_t expected_type, uint32_t endpoint, uint64_t id,
    void *payload, size_t *payload_size, int timeout_ms, int32_t *status)
{
    unsigned char *packet;
    struct iovec iov;
    struct msghdr msg;
    ssize_t n;
    uint32_t size;
    uint16_t type;
    int32_t wire_status;
    if (wait_fd(fd, POLLIN, timeout_ms) < 0) return -1;
    packet = malloc(MX_WIRE_HEADER + MICROX_IPC_MAX_PAYLOAD);
    if (packet == NULL) return -1;
    memset(&msg, 0, sizeof(msg));
    iov.iov_base = packet;
    iov.iov_len = MX_WIRE_HEADER + MICROX_IPC_MAX_PAYLOAD;
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    do { msg.msg_flags = 0; n = recvmsg(fd, &msg, 0); } while (n < 0 && errno == EINTR && !supervisor_stop && !service_stop);
    if (n >= 0 && (msg.msg_flags & MSG_TRUNC) != 0) {
        free(packet);
        errno = EMSGSIZE;
        return -1;
    }
    if (n < 0) { free(packet); return -1; }
    if ((size_t)n < MX_WIRE_HEADER || get32(packet) != MX_MAGIC ||
        get16(packet+4) != MICROX_IPC_VERSION ||
        (expected_type && get16(packet+6) != expected_type) ||
        (!expected_type && get16(packet+6) != MICROX_IPC_F_REPLY && get16(packet+6) != MICROX_IPC_F_ERROR) ||
        get32(packet+8) != endpoint || get64(packet+12) != id) {
        free(packet); errno = EPROTO; return -1;
    }
    type = get16(packet+6);
    wire_status = (int32_t)get32(packet+20);
    size = get32(packet+24);
    if (size > MICROX_IPC_MAX_PAYLOAD || (size_t)n != MX_WIRE_HEADER + size) {
        free(packet); errno = EMSGSIZE; return -1;
    }
    if ((type == MICROX_IPC_F_REPLY && wire_status != 0) ||
        (type == MICROX_IPC_F_ERROR && (wire_status <= 0 || size != 0))) {
        free(packet); errno = EPROTO; return -1;
    }
    if (payload_size == NULL || *payload_size < size || (size && payload == NULL)) {
        if (payload_size) *payload_size = size;
        free(packet); errno = EMSGSIZE; return -1;
    }
    if (size) memcpy(payload, packet+MX_WIRE_HEADER, size);
    *payload_size = size;
    if (status) *status = (int32_t)get32(packet+20);
    free(packet);
    return 0;
}

static int
peer_is_service_user(int fd)
{
    uid_t peer_uid;
    gid_t peer_gid;
#if defined(__FreeBSD__)
    struct xucred credentials;
    socklen_t credentials_length = sizeof(credentials);

    if (getsockopt(fd, SOL_LOCAL, LOCAL_PEERCRED, &credentials,
        &credentials_length) < 0)
        return -1;
    if (credentials_length != sizeof(credentials) ||
        credentials.cr_version != XUCRED_VERSION) {
        errno = EPROTO;
        return -1;
    }
    peer_uid = credentials.cr_uid;
    peer_gid = 0;
#elif defined(__APPLE__) || defined(__OpenBSD__) || defined(__NetBSD__)
    if (getpeereid(fd, &peer_uid, &peer_gid) < 0)
        return -1;
#elif defined(SO_PEERCRED)
    struct mx_peercred { pid_t pid; uid_t uid; gid_t gid; } cred;
    socklen_t cred_len = sizeof(cred);
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &cred_len) < 0)
        return -1;
    if (cred_len < sizeof(cred)) { errno = EPROTO; return -1; }
    peer_uid = cred.uid;
    peer_gid = cred.gid;
#else
    (void)fd;
    errno = ENOTSUP;
    return -1;
#endif
    (void)peer_gid;
    if (peer_uid != geteuid()) { errno = EACCES; return -1; }
    return 0;
}

static int
handle_client(int fd, uint32_t endpoint, microx_request_fn handler, void *context)
{
    unsigned char *packet, *reply;
    struct iovec iov;
    struct msghdr msg;
    ssize_t n;
    uint32_t size;
    uint16_t type;
    uint64_t id;
    size_t reply_size;
    int result;
    int32_t status;
    packet = malloc(MX_WIRE_HEADER + MICROX_IPC_MAX_PAYLOAD);
    reply = malloc(MICROX_IPC_MAX_PAYLOAD);
    if (!packet || !reply) { free(packet); free(reply); return -1; }
    if (peer_is_service_user(fd) < 0) { free(packet); free(reply); return -1; }
    if (wait_fd(fd, POLLIN, 5000) < 0) { free(packet); free(reply); return -1; }
    memset(&msg, 0, sizeof(msg));
    iov.iov_base = packet;
    iov.iov_len = MX_WIRE_HEADER + MICROX_IPC_MAX_PAYLOAD;
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    do { msg.msg_flags = 0; n = recvmsg(fd, &msg, 0); } while (n < 0 && errno == EINTR && !supervisor_stop && !service_stop);
    if (n <= 0) { free(packet); free(reply); return n == 0 ? 0 : -1; }
    if ((msg.msg_flags & MSG_TRUNC) != 0) { errno = EMSGSIZE; goto fail; }
    if ((size_t)n < MX_WIRE_HEADER || get32(packet) != MX_MAGIC ||
        get16(packet+4) != MICROX_IPC_VERSION || get32(packet+8) != endpoint) {
        errno = EPROTO; goto fail;
    }
    type = get16(packet+6); id = get64(packet+12); size = get32(packet+24);
    if (type != MICROX_IPC_F_REQUEST || id == 0 ||
        get32(packet+20) != 0 || size > MICROX_IPC_MAX_PAYLOAD ||
        (size_t)n != MX_WIRE_HEADER + size) { errno = EPROTO; goto fail; }
    reply_size = MICROX_IPC_MAX_PAYLOAD;
    errno = 0;
    result = handler(endpoint, id, packet+MX_WIRE_HEADER, size, reply, &reply_size, context);
    if (reply_size > MICROX_IPC_MAX_PAYLOAD) { errno = EMSGSIZE; goto fail; }
    status = result < 0 ? (errno ? errno : EIO) : 0;
    if (send_packet(fd, result < 0 ? MICROX_IPC_F_ERROR : MICROX_IPC_F_REPLY,
        endpoint, id, status, reply, result < 0 ? 0 : reply_size, 5000) < 0) goto fail;
    free(packet); free(reply); return 0;
fail:
    free(packet); free(reply); return -1;
}

int
microx_service_serve(const char *path, uint32_t endpoint,
    microx_request_fn handler, void *context)
{
    struct sockaddr_un sun;
    socklen_t len;
    struct stat st;
    int listener, client, saved, flags, ready;
    struct pollfd listener_poll;
    struct stat bound_socket;
    struct sigaction sa, old_int, old_term;
    sigset_t control_signals, old_mask;
    int have_int = 0, have_mask = 0;
    if (endpoint == 0 || handler == NULL) { errno = EINVAL; return -1; }
    if (make_address(path, &sun, &len) < 0) return -1;
    if (validate_socket_parent(path) < 0) return -1;
    if (lstat(path, &st) == 0) { errno = EADDRINUSE; return -1; }
    if (errno != ENOENT) return -1;
    listener = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (listener < 0) return -1;
    flags = fcntl(listener, F_GETFL, 0);
    if (flags < 0 || fcntl(listener, F_SETFL, flags | O_NONBLOCK) < 0 ||
        set_cloexec(listener) < 0 || set_nosigpipe(listener) < 0) {
        saved = errno; close(listener); errno = saved; return -1;
    }
    /*
     * Do not unlink on bind failure: the path may belong to another service.
     * Once bound, record the inode and only remove that exact socket later.
     */
    if (bind(listener, (struct sockaddr *)&sun, len) < 0) {
        saved = errno;
        close(listener);
        errno = saved;
        return -1;
    }
    if (lstat(path, &bound_socket) < 0) {
        saved = errno;
        close(listener);
        errno = saved;
        return -1;
    }
    if (!S_ISSOCK(bound_socket.st_mode) || bound_socket.st_uid != geteuid()) {
        close(listener);
        errno = EACCES;
        return -1;
    }
    if (chmod(path, MICROX_IPC_DEFAULT_MODE) < 0 ||
        listen(listener, MX_BACKLOG) < 0) {
        saved = errno;
        close(listener);
        unlink_bound_socket(path, &bound_socket);
        errno = saved;
        return -1;
    }
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = service_stop_handler;
    sigemptyset(&sa.sa_mask);
    service_stop = 0;
    if (sigaction(SIGINT, &sa, &old_int) < 0) {
        saved = errno; close(listener); unlink_bound_socket(path, &bound_socket); errno = saved; return -1;
    }
    have_int = 1;
    if (sigaction(SIGTERM, &sa, &old_term) < 0) {
        saved = errno;
        (void)sigaction(SIGINT, &old_int, NULL);
        close(listener); unlink_bound_socket(path, &bound_socket); errno = saved; return -1;
    }
    sigemptyset(&control_signals);
    sigaddset(&control_signals, SIGINT);
    sigaddset(&control_signals, SIGTERM);
    if (sigprocmask(SIG_UNBLOCK, &control_signals, &old_mask) < 0) {
        saved = errno;
        (void)sigaction(SIGINT, &old_int, NULL);
        (void)sigaction(SIGTERM, &old_term, NULL);
        close(listener);
        unlink_bound_socket(path, &bound_socket);
        errno = saved;
        return -1;
    }
    have_mask = 1;
    listener_poll.fd = listener;
    listener_poll.events = POLLIN;
    for (;;) {
        if (service_stop)
            break;
        listener_poll.revents = 0;
        ready = poll(&listener_poll, 1, 250);
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            saved = errno;
            goto listener_fail;
        }
        if (ready == 0)
            continue;
        if ((listener_poll.revents & POLLIN) == 0) {
            saved = EIO;
            goto listener_fail;
        }
        client = accept(listener, NULL, NULL);
        if (client < 0) {
            if (errno == EINTR || errno == EAGAIN ||
                errno == EWOULDBLOCK)
                continue;
            saved = errno;
            goto listener_fail;
        }
        flags = fcntl(client, F_GETFL, 0);
        if (flags >= 0 && fcntl(client, F_SETFL, flags & ~O_NONBLOCK) == 0 &&
            set_cloexec(client) == 0 && set_nosigpipe(client) == 0 &&
            set_socket_buffers(client) == 0)
            (void)handle_client(client, endpoint, handler, context);
        close(client);
    }
    close(listener);
    unlink_bound_socket(path, &bound_socket);
    if (have_int) (void)sigaction(SIGINT, &old_int, NULL);
    (void)sigaction(SIGTERM, &old_term, NULL);
    if (have_mask) (void)sigprocmask(SIG_SETMASK, &old_mask, NULL);
    return 0;

listener_fail:
    close(listener);
    unlink_bound_socket(path, &bound_socket);
    if (have_int) (void)sigaction(SIGINT, &old_int, NULL);
    (void)sigaction(SIGTERM, &old_term, NULL);
    if (have_mask) (void)sigprocmask(SIG_SETMASK, &old_mask, NULL);
    errno = saved;
    return -1;
}

int
microx_call(const char *path, uint32_t endpoint, const void *request,
    size_t request_size, void *reply, size_t *reply_size, int timeout_ms)
{
    static uint64_t next_id = 1;
    struct sockaddr_un sun;
    struct timespec start;
    socklen_t len;
    uint64_t id;
    int fd, saved, flags, rc, remaining;
    int32_t status = 0;
    if (request_size > MICROX_IPC_MAX_PAYLOAD) { errno = EMSGSIZE; return -1; }
    if (endpoint == 0 || (request_size && request == NULL) || reply_size == NULL ||
        timeout_ms < 0) { errno = EINVAL; return -1; }
    if (make_address(path, &sun, &len) < 0) return -1;
    if (clock_gettime(CLOCK_MONOTONIC, &start) < 0)
        return -1;
    fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (fd < 0) return -1;
    if (set_cloexec(fd) < 0 || set_nosigpipe(fd) < 0 ||
        set_socket_buffers(fd) < 0) {
        saved = errno; close(fd); errno = saved; return -1;
    }
    flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0)
        goto fail;
    rc = connect(fd, (struct sockaddr *)&sun, len);
    if (rc < 0 && (errno == EINPROGRESS || errno == EAGAIN)) {
        if (remaining_timeout(&start, timeout_ms, &remaining) < 0 ||
            wait_fd(fd, POLLOUT, remaining) < 0)
            goto fail;
        { int error = 0; socklen_t elen = sizeof(error);
          if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &elen) < 0) goto fail;
          if (error) { errno = error; goto fail; } }
    } else if (rc < 0) goto fail;
    /*
     * Authenticate the server as well as the client.  The pathname and its
     * directory permissions prevent replacement by unrelated users; peer
     * credentials ensure a connected endpoint is owned by this service UID.
     */
    if (peer_is_service_user(fd) < 0)
        goto fail;
    if (fcntl(fd, F_SETFL, flags) < 0)
        goto fail;
    id = __sync_fetch_and_add(&next_id, 1);
    if (id == 0) id = __sync_fetch_and_add(&next_id, 1);
    if (remaining_timeout(&start, timeout_ms, &remaining) < 0 ||
        send_packet(fd, MICROX_IPC_F_REQUEST, endpoint, id, 0, request,
        request_size, remaining) < 0)
        goto fail;
    if (remaining_timeout(&start, timeout_ms, &remaining) < 0)
        goto fail;
    rc = recv_packet(fd, 0, endpoint, id, reply, reply_size, remaining,
        &status);
    if (rc < 0) goto fail;
    close(fd);
    if (status != 0) { errno = status > 0 ? status : EIO; return -1; }
    return 0;
fail:
    saved = errno; close(fd); errno = saved; return -1;
}

struct child_state {
    pid_t pid;
    pid_t pgid;
    unsigned restarts;
    struct timespec next_start;
    dev_t socket_dev;
    ino_t socket_ino;
    int socket_bound;
    int disabled;
};

static void
close_inherited_fds_except(int keep_fd)
{
#if defined(__linux__) && defined(SYS_close_range)
    int first_ok = keep_fd == 3 ||
        syscall(SYS_close_range, 3U, (unsigned)keep_fd - 1U, 0U) == 0;
    int second_ok = syscall(SYS_close_range, (unsigned)keep_fd + 1U,
        ~0U, 0U) == 0;

    if (first_ok && second_ok)
        return;
#endif
    {
        long maxfd = sysconf(_SC_OPEN_MAX);
        long fd;

        if (maxfd < 0 || maxfd > 1048576)
            maxfd = 1048576;
        for (fd = 3; fd < maxfd; fd++)
            if (fd != keep_fd)
                (void)close((int)fd);
    }
}

static void
report_exec_error(int fd, int error)
{
    const unsigned char *p = (const unsigned char *)&error;
    size_t left = sizeof(error);

    while (left != 0) {
        ssize_t n = write(fd, p, left);

        if (n > 0) {
            p += n;
            left -= (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
}

static int
start_child(const struct microx_service_spec *spec, struct child_state *state)
{
    int error_pipe[2], flags, child_error = 0;
    size_t received = 0;
    pid_t pid;

    if (pipe(error_pipe) < 0)
        return -1;
    flags = fcntl(error_pipe[0], F_GETFD);
    if (flags < 0 || fcntl(error_pipe[0], F_SETFD, flags | FD_CLOEXEC) < 0)
        goto pipe_fail;
    flags = fcntl(error_pipe[1], F_GETFD);
    if (flags < 0 || fcntl(error_pipe[1], F_SETFD, flags | FD_CLOEXEC) < 0)
        goto pipe_fail;

    pid = fork();
    if (pid < 0)
        goto pipe_fail;
    if (pid == 0) {
        char *const fallback[] = { (char *)(uintptr_t)spec->program, NULL };
        char *const empty_environment[] = { NULL };

        (void)close(error_pipe[0]);
        if (setpgid(0, 0) < 0) {
            report_exec_error(error_pipe[1], errno);
            _exit(126);
        }
        close_inherited_fds_except(error_pipe[1]);
        /*
         * A service must not inherit a caller's blocked signals. In
         * particular, a blocked SIGTERM defeats the supervisor's shutdown
         * protocol even after the service installs its own handler.
         */
        {
            sigset_t empty_mask;

            sigemptyset(&empty_mask);
            if (sigprocmask(SIG_SETMASK, &empty_mask, NULL) < 0) {
                report_exec_error(error_pipe[1], errno);
                _exit(126);
            }
        }
        if (spec->drop_privileges) {
            /* Do not carry any supplementary group membership into a service. */
            if (setgroups(0, NULL) < 0 ||
                setgid(spec->run_gid) < 0 || setuid(spec->run_uid) < 0) {
                report_exec_error(error_pipe[1], errno);
                _exit(126);
            }
            if (getuid() != spec->run_uid || geteuid() != spec->run_uid ||
                getgid() != spec->run_gid || getegid() != spec->run_gid) {
                report_exec_error(error_pipe[1], EPERM);
                _exit(126);
            }
        }
        execve(spec->program, spec->argv ? spec->argv : fallback,
            empty_environment);
        report_exec_error(error_pipe[1], errno);
        _exit(127);
    }

    (void)close(error_pipe[1]);
    if (setpgid(pid, pid) < 0 && errno != EACCES && errno != ESRCH) {
        int saved = errno;

        (void)kill(pid, SIGKILL);
        while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
        (void)close(error_pipe[0]);
        errno = saved;
        return -1;
    }
    while (received < sizeof(child_error)) {
        ssize_t n = read(error_pipe[0],
            (unsigned char *)&child_error + received,
            sizeof(child_error) - received);

        if (n > 0) {
            received += (size_t)n;
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            int saved = errno;

            (void)kill(-pid, SIGKILL);
            while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
            (void)close(error_pipe[0]);
            errno = saved;
            return -1;
        }
    }
    (void)close(error_pipe[0]);
    if (received != 0) {
        int saved = received == sizeof(child_error) ? child_error : EPROTO;

        while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
        errno = saved > 0 ? saved : EIO;
        return -1;
    }
    state->pid = pid;
    state->pgid = pid;
    return 0;

pipe_fail:
    {
        int saved = errno;

        (void)close(error_pipe[0]);
        (void)close(error_pipe[1]);
        errno = saved;
        return -1;
    }
}

static void
remember_service_socket(const struct microx_service_spec *spec,
    struct child_state *state)
{
    struct stat st;
    uid_t owner = spec->drop_privileges ? spec->run_uid : geteuid();

    if (state->socket_bound || lstat(spec->socket_path, &st) < 0)
        return;
    if (S_ISSOCK(st.st_mode) && st.st_uid == owner) {
        state->socket_dev = st.st_dev;
        state->socket_ino = st.st_ino;
        state->socket_bound = 1;
    }
}

static void
cleanup_service_socket(const struct microx_service_spec *spec,
    const struct child_state *state)
{
    struct stat st;

    /*
     * Never remove a pathname merely because its owner matches the service
     * UID. Only remove the exact socket inode observed while this child ran.
     */
    if (state->socket_bound &&
        lstat(spec->socket_path, &st) == 0 && S_ISSOCK(st.st_mode) &&
        st.st_uid == (spec->drop_privileges ? spec->run_uid : geteuid()) &&
        st.st_dev == state->socket_dev && st.st_ino == state->socket_ino)
        (void)unlink(spec->socket_path);
}

static void
add_ms(struct timespec *ts, unsigned ms)
{
    ts->tv_sec += ms / 1000;
    ts->tv_nsec += (long)(ms % 1000) * 1000000L;
    if (ts->tv_nsec >= 1000000000L) { ts->tv_sec++; ts->tv_nsec -= 1000000000L; }
}

int
microx_supervisor_run(const struct microx_service_spec *specs, size_t count)
{
    struct child_state *states;
    struct sigaction sa, old_int, old_term;
    sigset_t control_signals, old_mask;
    size_t i;
    int status, failed = 0, failure_errno = 0, have_mask = 0;
    struct timespec now, delay = { .tv_sec = 0, .tv_nsec = 10000000L };
    if (!specs || count == 0 || count > MX_MAX_SERVICES) { errno = EINVAL; return -1; }
    states = calloc(count, sizeof(*states));
    if (!states) return -1;
    memset(&sa, 0, sizeof(sa)); sa.sa_handler = stop_handler; sigemptyset(&sa.sa_mask);
    supervisor_stop = 0;
    if (sigaction(SIGINT, &sa, &old_int) < 0) { free(states); return -1; }
    if (sigaction(SIGTERM, &sa, &old_term) < 0) {
        int saved = errno;
        (void)sigaction(SIGINT, &old_int, NULL);
        free(states);
        errno = saved;
        return -1;
    }
    sigemptyset(&control_signals);
    sigaddset(&control_signals, SIGINT);
    sigaddset(&control_signals, SIGTERM);
    if (sigprocmask(SIG_UNBLOCK, &control_signals, &old_mask) < 0) {
        int saved = errno;
        (void)sigaction(SIGINT, &old_int, NULL);
        (void)sigaction(SIGTERM, &old_term, NULL);
        free(states);
        errno = saved;
        return -1;
    }
    have_mask = 1;
    /* Validate the entire table before starting any child process. */
    for (i = 0; i < count; i++) {
        size_t j;
        if (!specs[i].name || specs[i].name[0] == '\0' ||
            !specs[i].program || specs[i].program[0] == '\0' ||
            !valid_absolute_socket_path(specs[i].socket_path) ||
            strlen(specs[i].socket_path) >= sizeof(((struct sockaddr_un *)0)->sun_path) ||
            specs[i].endpoint == 0) {
            failure_errno = EINVAL; failed = 1; break;
        }
        if (specs[i].drop_privileges && geteuid() != 0) {
            failure_errno = EPERM; failed = 1; break;
        }
        if (specs[i].drop_privileges &&
            (specs[i].run_uid == 0 || specs[i].run_gid == 0)) {
            failure_errno = EINVAL; failed = 1; break;
        }
        for (j = 0; j < i; j++) {
            if (specs[i].endpoint == specs[j].endpoint ||
                strcmp(specs[i].name, specs[j].name) == 0 ||
                strcmp(specs[i].socket_path, specs[j].socket_path) == 0) {
                failure_errno = EEXIST; failed = 1; break;
            }
        }
        if (failed) break;
        if (validate_service_socket_parent(&specs[i]) < 0) {
            failure_errno = errno; failed = 1; break;
        }
        {
            struct stat socket_st;
            if (lstat(specs[i].socket_path, &socket_st) == 0) {
                failure_errno = EADDRINUSE; failed = 1; break;
            }
            if (errno != ENOENT) {
                failure_errno = errno; failed = 1; break;
            }
        }
    }
    for (i = 0; i < count && !failed && !supervisor_stop; i++) {
        if (start_child(&specs[i], &states[i]) < 0) {
            failure_errno = errno;
            syslog(LOG_ERR, "MicroX service %s could not start: %s",
                specs[i].name, strerror(failure_errno));
            states[i].disabled = 1;
        }
    }
    while (!supervisor_stop && !failed) {
        int any_active = 0;

        if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) {
            failure_errno = errno;
            failed = 1;
            break;
        }
        for (i = 0; i < count; i++) {
            pid_t p;

            if (states[i].disabled)
                continue;
            any_active = 1;
            if (states[i].pid == 0) {
                if (states[i].next_start.tv_sec > now.tv_sec ||
                    (states[i].next_start.tv_sec == now.tv_sec && states[i].next_start.tv_nsec > now.tv_nsec))
                    continue;
                if (specs[i].max_restarts &&
                    states[i].restarts >= specs[i].max_restarts) {
                    /* Exhaust this service alone; peers keep running. */
                    syslog(LOG_ERR,
                        "MicroX service %s disabled after %u restarts",
                        specs[i].name, states[i].restarts);
                    states[i].disabled = 1;
                    continue;
                }
                if (start_child(&specs[i], &states[i]) < 0) {
                    failure_errno = errno;
                    syslog(LOG_ERR, "MicroX service %s restart failed: %s",
                        specs[i].name, strerror(failure_errno));
                    states[i].disabled = 1;
                    continue;
                }
                states[i].restarts++;
                continue;
            }
            remember_service_socket(&specs[i], &states[i]);
            p = waitpid(states[i].pid, &status, WNOHANG);
            if (p == states[i].pid) {
                /* Kill any workers left behind by a crashed service process. */
                (void)kill(-states[i].pgid, SIGKILL);
                states[i].pid = 0;
                states[i].pgid = 0;
                cleanup_service_socket(&specs[i], &states[i]);
                states[i].socket_bound = 0;
                states[i].next_start = now;
                add_ms(&states[i].next_start, specs[i].restart_delay_ms ? specs[i].restart_delay_ms : 250);
            } else if (p < 0 && errno != EINTR) { failure_errno = errno; failed = 1; break; }
        }
        if (!any_active) {
            if (failure_errno == 0)
                failure_errno = ELOOP;
            failed = 1;
            break;
        }
        if (!supervisor_stop && !failed)
            (void)nanosleep(&delay, NULL);
    }
    for (i = 0; i < count; i++) if (states[i].pgid > 0)
        (void)kill(-states[i].pgid, SIGTERM);
    {
        unsigned waited;
        for (waited = 0; waited < 2000; waited += 50) {
            int remaining = 0;
            for (i = 0; i < count; i++) {
                if (states[i].pid > 0) {
                    pid_t p = waitpid(states[i].pid, NULL, WNOHANG);
                    if (p == states[i].pid || (p < 0 && errno == ECHILD))
                        states[i].pid = 0;
                    else
                        remaining++;
                }
                if (states[i].pgid > 0 &&
                    (kill(-states[i].pgid, 0) == 0 || errno == EPERM))
                    remaining++;
                else if (states[i].pgid > 0 && errno == ESRCH)
                    states[i].pgid = 0;
            }
            if (remaining == 0) break;
            { struct timespec pause = { .tv_sec = 0, .tv_nsec = 50000000L }; (void)nanosleep(&pause, NULL); }
        }
        for (i = 0; i < count; i++) if (states[i].pgid > 0)
            (void)kill(-states[i].pgid, SIGKILL);
        for (i = 0; i < count; i++) if (states[i].pid > 0)
            while (waitpid(states[i].pid, NULL, 0) < 0 && errno == EINTR) {}
    }
    for (i = 0; i < count; i++)
        cleanup_service_socket(&specs[i], &states[i]);
    (void)sigaction(SIGINT, &old_int, NULL);
    (void)sigaction(SIGTERM, &old_term, NULL);
    if (have_mask) (void)sigprocmask(SIG_SETMASK, &old_mask, NULL);
    free(states);
    if (failed) { errno = failure_errno ? failure_errno : ECHILD; return -1; }
    return 0;
}
