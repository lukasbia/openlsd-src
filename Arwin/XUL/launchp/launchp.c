/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 * OpenLSD modification notice: OpenLSD disk application launcher.
 */
#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "microx_service.h"
#include "launchp_protocol.h"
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
    (void)signo;
    while (waitpid(-1, NULL, WNOHANG) > 0)
        ;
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

/* Resolve each path component relative to an already-open directory. */
static int
open_executable(int bundle_fd, const char *path)
{
    char copy[PATH_MAX], *part, *saveptr = NULL, *next;
    struct stat st;
    int dirfd, fd = -1;

    if (path[0] == '\0' || strlen(path) >= sizeof(copy)) {
        errno = EINVAL;
        return -1;
    }
    (void)strcpy(copy, path);
    dirfd = dup(bundle_fd);
    if (dirfd < 0)
        return -1;
    part = strtok_r(copy, "/", &saveptr);
    if (part == NULL) {
        close(dirfd);
        errno = EINVAL;
        return -1;
    }
    while (part != NULL) {
        next = strtok_r(NULL, "/", &saveptr);
        if (strcmp(part, ".") == 0 || strcmp(part, "..") == 0) {
            errno = EINVAL;
            goto fail;
        }
        if (next != NULL) {
            int child = openat(dirfd, part,
                O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
            if (child < 0)
                goto fail;
            if (fstat(child, &st) < 0) {
                int saved = errno;
                close(child);
                errno = saved;
                goto fail;
            }
            if ((st.st_mode & (S_IWGRP | S_IWOTH)) != 0) {
                close(child);
                errno = EPERM;
                goto fail;
            }
            close(dirfd);
            dirfd = child;
        } else {
            fd = openat(dirfd, part, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
            if (fd < 0)
                goto fail;
            if (fstat(fd, &st) < 0) {
                int saved = errno;
                close(fd);
                errno = saved;
                goto fail;
            }
            if (!S_ISREG(st.st_mode) ||
                (st.st_mode & (S_IWGRP | S_IWOTH | S_ISUID | S_ISGID)) != 0 ||
                (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) == 0) {
                close(fd);
                errno = EPERM;
                goto fail;
            }
        }
        part = next;
    }
    close(dirfd);
    return fd;
fail:
    {
        int saved = errno;
        close(dirfd);
        errno = saved;
    }
    return -1;
}

static int
launch_app(const char *apps_dir, const char *id, pid_t *pid_out)
{
    char bundle_name[LAUNCHP_APP_ID_MAX + 5], executable[PATH_MAX];
    char *child_argv[2];
    int apps_fd = -1, bundle_fd = -1, exec_fd = -1, saved;
    int exec_pipe[2], pipe_flags, exec_error = 0;
    ssize_t pipe_read;
    struct stat st;
    pid_t pid;

    if (!valid_id(id)) {
        errno = EINVAL;
        return -1;
    }
    apps_fd = open(apps_dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (apps_fd < 0)
        return -1;
    if (fstat(apps_fd, &st) < 0 || !S_ISDIR(st.st_mode) ||
        (st.st_mode & (S_IWGRP | S_IWOTH)) != 0) {
        errno = EPERM;
        goto fail;
    }
    (void)snprintf(bundle_name, sizeof(bundle_name), "%s.app", id);
    bundle_fd = openat(apps_fd, bundle_name,
        O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (bundle_fd < 0)
        goto fail;
    if (fstat(bundle_fd, &st) < 0 || !S_ISDIR(st.st_mode) ||
        (st.st_mode & (S_IWGRP | S_IWOTH)) != 0) {
        errno = EPERM;
        goto fail;
    }
    if (read_manifest(bundle_fd, executable, sizeof(executable)) < 0)
        goto fail;
    exec_fd = open_executable(bundle_fd, executable);
    if (exec_fd < 0)
        goto fail;

    if (pipe(exec_pipe) < 0)
        goto fail;
    pipe_flags = fcntl(exec_pipe[1], F_GETFD);
    if (pipe_flags < 0 ||
        fcntl(exec_pipe[1], F_SETFD, pipe_flags | FD_CLOEXEC) < 0) {
        close(exec_pipe[0]);
        close(exec_pipe[1]);
        goto fail;
    }
    pid = fork();
    if (pid < 0) {
        close(exec_pipe[0]);
        close(exec_pipe[1]);
        goto fail;
    }
    if (pid == 0) {
        int child_error;
        close(exec_pipe[0]);
        (void)setsid();
        child_argv[0] = (char *)id;
        child_argv[1] = NULL;
        (void)fexecve(exec_fd, child_argv, environ);
        child_error = errno;
        (void)write(exec_pipe[1], &child_error, sizeof(child_error));
        _exit(127);
    }
    close(exec_pipe[1]);
    do {
        pipe_read = read(exec_pipe[0], &exec_error, sizeof(exec_error));
    } while (pipe_read < 0 && errno == EINTR);
    close(exec_pipe[0]);
    if (pipe_read != 0) {
        if (pipe_read > 0)
            errno = exec_error > 0 ? exec_error : EIO;
        saved = errno;
        (void)waitpid(pid, NULL, 0);
        errno = saved;
        goto fail;
    }
    *pid_out = pid;
    close(exec_fd);
    close(bundle_fd);
    close(apps_fd);
    return 0;
fail:
    saved = errno;
    if (exec_fd >= 0) close(exec_fd);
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
    const char *socket_path = NULL, *apps_dir = DEFAULT_APPS;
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
    memset(&child_action, 0, sizeof(child_action));
    child_action.sa_handler = reap_children;
    child_action.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigemptyset(&child_action.sa_mask);
    if (sigaction(SIGCHLD, &child_action, NULL) < 0) {
        perror("launchp: sigaction");
        return 1;
    }
    if (microx_service_serve(socket_path, LAUNCHP_ENDPOINT,
        handle_request, (void *)apps_dir) < 0) {
        perror("launchp");
        return 1;
    }
    return 0;
}
