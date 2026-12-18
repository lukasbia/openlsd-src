/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 * OpenLSD modification notice: OpenLSD disk application launcher.
 */
#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "microx_service.h"
#include "launchp_protocol.h"
#include "bsd/launchp_bsd_exec.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;

#define MANIFEST_MAX 4096
#define DEFAULT_APPS "/Applications"

static void
reap_children(int signo)
{
    int saved_errno = errno;
    pid_t pid;

    (void)signo;
    for (;;) {
        pid = waitpid(-1, NULL, WNOHANG);
        if (pid > 0 || (pid < 0 && errno == EINTR))
            continue;
        break;
    }
    errno = saved_errno;
}

static int
valid_id(const char *id)
{
    size_t i, n;
    if (id == NULL || (n = strlen(id)) == 0 || n >= LAUNCHP_APP_ID_MAX)
        return 0;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-'))
            return 0;
    }
    return strcmp(id, ".") != 0 && strcmp(id, "..") != 0;
}

static int
read_manifest(int bundle_fd, char *executable, size_t capacity)
{
    char data[MANIFEST_MAX + 1], *line, *saveptr = NULL;
    struct stat st;
    ssize_t n;
    size_t used = 0;
    int fd, found = 0;

    fd = openat(bundle_fd, "launch.conf", O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
        return -1;
    if (fstat(fd, &st) < 0) {
        int saved = errno;
        close(fd);
        errno = saved;
        return -1;
    }
    if (!S_ISREG(st.st_mode) ||
        (st.st_mode & (S_IWGRP | S_IWOTH)) != 0) {
        close(fd);
        errno = EPERM;
        return -1;
    }
    while (used < sizeof(data)) {
        n = read(fd, data + used, sizeof(data) - used);
        if (n > 0) {
            used += (size_t)n;
            continue;
        }
        if (n == 0)
            break;
        if (errno == EINTR)
            continue;
        {
            int saved = errno;
            close(fd);
            errno = saved;
            return -1;
        }
    }
    close(fd);
    if (used >= MANIFEST_MAX) {
        errno = EFBIG;
        return -1;
    }
    if (memchr(data, '\0', used) != NULL) {
        errno = EINVAL;
        return -1;
    }
    data[used] = '\0';
    for (line = strtok_r(data, "\n", &saveptr); line != NULL;
        line = strtok_r(NULL, "\n", &saveptr)) {
        char *value;
        size_t len;
        while (*line == ' ' || *line == '\t' || *line == '\r')
            line++;
        if (*line == '\0' || *line == '#')
            continue;
        if (strncmp(line, "Executable=", 11) != 0 || found) {
            errno = EINVAL;
            return -1;
        }
        value = line + 11;
        len = strlen(value);
        if (len != 0 && value[len - 1] == '\r')
            value[--len] = '\0';
        if (memchr(value, '\r', len) != NULL) {
            errno = EINVAL;
            return -1;
        }
        if (len == 0 || len >= capacity || value[0] == '/' ||
            strstr(value, "..") != NULL || strchr(value, '\\') != NULL) {
            errno = EINVAL;
            return -1;
        }
        (void)strcpy(executable, value);
        found = 1;
    }
    if (!found) {
        errno = ENOENT;
        return -1;
    }
    return 0;
}


static int
launch_app(const char *apps_dir, const char *id, pid_t *pid_out)
{
    char bundle_name[LAUNCHP_APP_ID_MAX + 5], executable[PATH_MAX];
    int apps_fd = -1, bundle_fd = -1, saved;
    struct stat st;
    pid_t pid;

    if (!valid_id(id)) {
        errno = EINVAL;
        return -1;
    }
    apps_fd = open(apps_dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (apps_fd < 0)
        return -1;
    if (fstat(apps_fd, &st) < 0)
        goto fail;
    if (!S_ISDIR(st.st_mode) ||
        (st.st_mode & (S_IWGRP | S_IWOTH)) != 0) {
        errno = EPERM;
        goto fail;
    }
    (void)snprintf(bundle_name, sizeof(bundle_name), "%s.app", id);
    bundle_fd = openat(apps_fd, bundle_name,
        O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (bundle_fd < 0)
        goto fail;
    if (fstat(bundle_fd, &st) < 0)
        goto fail;
    if (!S_ISDIR(st.st_mode) ||
        (st.st_mode & (S_IWGRP | S_IWOTH)) != 0) {
        errno = EPERM;
        goto fail;
    }
    if (read_manifest(bundle_fd, executable, sizeof(executable)) < 0)
        goto fail;
    if (launchp_bsd_exec(bundle_fd, executable, id, &pid) < 0)
        goto fail;
    *pid_out = pid;
    close(bundle_fd);
    close(apps_fd);
    return 0;
fail:
    saved = errno;
    if (bundle_fd >= 0) close(bundle_fd);
    if (apps_fd >= 0) close(apps_fd);
    errno = saved;
    return -1;
}

static int
handle_request(uint32_t endpoint, uint64_t request_id, const void *request,
    size_t request_size, void *reply, size_t *reply_size, void *context)
{
    const struct launchp_request *input = request;
    struct launchp_reply output;
    pid_t pid;
    (void)request_id;

    if (endpoint != LAUNCHP_ENDPOINT || request == NULL ||
        request_size != sizeof(*input) || reply == NULL ||
        reply_size == NULL || *reply_size < sizeof(output)) {
        errno = EINVAL;
        return -1;
    }
    if (memchr(input->app_id, '\0', sizeof(input->app_id)) == NULL ||
        !valid_id(input->app_id)) {
        errno = EINVAL;
        return -1;
    }
    if (launch_app((const char *)context, input->app_id, &pid) < 0)
        return -1;
    output.pid = (int32_t)pid;
    memcpy(reply, &output, sizeof(output));
    *reply_size = sizeof(output);
    return 0;
}

int
main(int argc, char **argv)
{
    const char *socket_path = NULL;
    char default_apps[] = DEFAULT_APPS;
    char *apps_dir = default_apps;
    struct sigaction child_action;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-s") == 0 && i + 1 < argc)
            socket_path = argv[++i];
        else if (strcmp(argv[i], "-d") == 0 && i + 1 < argc)
            apps_dir = argv[++i];
        else {
            fprintf(stderr, "usage: %s -s socket-path [-d disk-apps-dir]\n", argv[0]);
            return 2;
        }
    }
    if (socket_path == NULL || socket_path[0] != '/' || apps_dir[0] != '/') {
        fprintf(stderr, "%s: absolute socket and disk application paths required\n", argv[0]);
        return 2;
    }
    if (geteuid() == 0) {
        fprintf(stderr, "%s: refusing to run as root\n", argv[0]);
        return 1;
    }
    memset(&child_action, 0, sizeof(child_action));
    child_action.sa_handler = reap_children;
    child_action.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigemptyset(&child_action.sa_mask);
    if (sigaction(SIGCHLD, &child_action, NULL) < 0) {
        perror("launchp: sigaction");
        return 1;
    }
    if (microx_service_serve(socket_path, LAUNCHP_ENDPOINT,
        handle_request, apps_dir) < 0) {
        perror("launchp");
        return 1;
    }
    return 0;
}
