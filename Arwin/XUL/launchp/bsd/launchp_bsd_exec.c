/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 * OpenLSD BSD process execution adapter.
 *
 * Uses BSD descriptor-relative filesystem APIs and fexecve(2); no shell
 * command parsing or path lookup is performed after validation.
 */
#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "launchp_bsd_exec.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static int
open_executable(int bundle_fd, const char *path)
{
    char copy[PATH_MAX], *part, *saveptr = NULL, *next;
    struct stat st;
    int dirfd, fd = -1;

    if (path == NULL || path[0] == '\0' || strlen(path) >= sizeof(copy)) {
        errno = EINVAL;
        return -1;
    }
    strcpy(copy, path);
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
        int child;
        next = strtok_r(NULL, "/", &saveptr);
        if (strcmp(part, ".") == 0 || strcmp(part, "..") == 0) {
            errno = EINVAL;
            goto fail;
        }
        if (next != NULL) {
            child = openat(dirfd, part,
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
                fd = -1;
                errno = saved;
                goto fail;
            }
            if (!S_ISREG(st.st_mode) ||
                (st.st_mode & (S_IWGRP | S_IWOTH | S_ISUID | S_ISGID)) != 0 ||
                (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) == 0) {
                close(fd);
                fd = -1;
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

static void
report_exec_error(int fd, int error)
{
    const char *bytes = (const char *)&error;
    size_t remaining = sizeof(error);

    while (remaining != 0) {
        ssize_t written = write(fd, bytes, remaining);

        if (written > 0) {
            bytes += written;
            remaining -= (size_t)written;
        } else if (written < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
}

int
launchp_bsd_exec(int bundle_fd, const char *relative_path,
    const char *app_id, pid_t *pid_out)
{
    char *child_argv[2];
    int exec_fd, pipefd[2], flags, child_error = 0, saved;
    ssize_t n;
    size_t received = 0;
    pid_t pid;

    if (bundle_fd < 0 || app_id == NULL || pid_out == NULL) {
        errno = EINVAL;
        return -1;
    }
    exec_fd = open_executable(bundle_fd, relative_path);
    if (exec_fd < 0)
        return -1;
    if (pipe(pipefd) < 0) {
        saved = errno;
        close(exec_fd);
        errno = saved;
        return -1;
    }
    flags = fcntl(pipefd[1], F_GETFD);
    if (flags < 0 || fcntl(pipefd[1], F_SETFD, flags | FD_CLOEXEC) < 0) {
        saved = errno;
        close(pipefd[0]);
        close(pipefd[1]);
        close(exec_fd);
        errno = saved;
        return -1;
    }
    pid = fork();
    if (pid < 0) {
        saved = errno;
        close(pipefd[0]);
        close(pipefd[1]);
        close(exec_fd);
        errno = saved;
        return -1;
    }
    if (pid == 0) {
        sigset_t empty_mask;

        close(pipefd[0]);
        sigemptyset(&empty_mask);
        if (sigprocmask(SIG_SETMASK, &empty_mask, NULL) < 0) {
            child_error = errno;
            report_exec_error(pipefd[1], child_error);
            _exit(127);
        }
        (void)setsid();
        child_argv[0] = (char *)(uintptr_t)app_id;
        child_argv[1] = NULL;
        fexecve(exec_fd, child_argv, environ);
        child_error = errno;
        report_exec_error(pipefd[1], child_error);
        _exit(127);
    }
    close(pipefd[1]);
    while (received < sizeof(child_error)) {
        n = read(pipefd[0], (char *)&child_error + received,
            sizeof(child_error) - received);
        if (n > 0) {
            received += (size_t)n;
            continue;
        }
        if (n == 0)
            break;
        if (errno == EINTR)
            continue;
        saved = errno;
        close(pipefd[0]);
        (void)waitpid(pid, NULL, 0);
        close(exec_fd);
        errno = saved;
        return -1;
    }
    close(pipefd[0]);
    close(exec_fd);
    if (received != 0) {
        saved = received == sizeof(child_error) ? child_error : EIO;
        (void)waitpid(pid, NULL, 0);
        errno = saved;
        return -1;
    }
    *pid_out = pid;
    return 0;
}
