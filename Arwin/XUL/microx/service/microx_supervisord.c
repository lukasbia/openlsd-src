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
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#define MICROX_CONFIG_MAX_SERVICES 64
#define MICROX_CONFIG_MAX_ARGS 128
#define MICROX_CONFIG_MAX_LINE 8192

struct loaded_config {
    struct microx_service_spec specs[MICROX_CONFIG_MAX_SERVICES];
    char *lines[MICROX_CONFIG_MAX_SERVICES];
    char **argv[MICROX_CONFIG_MAX_SERVICES];
    size_t count;
};

static int
parse_id(const char *text, unsigned long max, unsigned long *value)
{
    char *end;
    const unsigned char *cursor;
    unsigned long parsed;

    if (text == NULL || text[0] == '\0')
        return -1;
    for (cursor = (const unsigned char *)text; *cursor != '\0'; cursor++)
        if (*cursor < '0' || *cursor > '9')
            return -1;
    errno = 0;
    parsed = strtoul(text, &end, 10);
    if (errno != 0 || text[0] == '\0' || *end != '\0' || parsed > max)
        return -1;
    *value = parsed;
    return 0;
}

static void
free_config(struct loaded_config *config)
{
    size_t i;

    for (i = 0; i < config->count; i++) {
        free(config->argv[i]);
        free(config->lines[i]);
    }
    memset(config, 0, sizeof(*config));
}

/*
 * Config format is deliberately not a shell language:
 * name endpoint socket-path uid gid program [arg ...]
 * Use '-' for both uid and gid to retain the supervisor's credentials.
 * Fields are whitespace-delimited; quoting and expansion are not supported.
 */
static int
load_config(const char *path, struct loaded_config *config)
{
    struct stat st;
    FILE *file;
    char *line = NULL;
    size_t capacity = 0;
    ssize_t length;
    int fd, saved = 0, result = -1;

    memset(config, 0, sizeof(*config));
    fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
        return -1;
    if (fstat(fd, &st) < 0)
        goto out_fd;
    if (!S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
        (st.st_mode & (S_IWGRP | S_IWOTH)) != 0) {
        errno = EPERM;
        goto out_fd;
    }
    file = fdopen(fd, "r");
    if (file == NULL)
        goto out_fd;
    fd = -1;

    while ((length = getline(&line, &capacity, file)) >= 0) {
        char *token, *saveptr = NULL;
        char *tokens[MICROX_CONFIG_MAX_ARGS];
        size_t count = 0, i;
        unsigned long endpoint, uid_value = 0, gid_value = 0;
        int have_uid, have_gid;

        if ((size_t)length > MICROX_CONFIG_MAX_LINE) {
            errno = E2BIG;
            goto out_file;
        }
        if (memchr(line, '\0', (size_t)length) != NULL) {
            errno = EINVAL;
            goto out_file;
        }
        /*
         * Keep an owned copy because getline() reuses its buffer and the
         * supervisor retains argv pointers until every child has stopped.
         */
        {
            char *owned_line = strdup(line);
            if (owned_line == NULL)
                goto out_file;
            saveptr = NULL;
            token = strtok_r(owned_line, " \t\r\n", &saveptr);
            if (token == NULL || token[0] == '#') {
                free(owned_line);
                continue;
            }
            do {
                /* A comment may follow a complete record on the same line. */
                if (token[0] == '#')
                    break;
                if (count == MICROX_CONFIG_MAX_ARGS) {
                    free(owned_line);
                    errno = E2BIG;
                    goto out_file;
                }
                tokens[count++] = token;
                token = strtok_r(NULL, " \t\r\n", &saveptr);
            } while (token != NULL);
            if (count == 0) {
                free(owned_line);
                continue;
            }

            if (count < 6 || config->count == MICROX_CONFIG_MAX_SERVICES ||
                tokens[0][0] == '\0' || tokens[2][0] != '/' ||
                strlen(tokens[2]) >= sizeof(((struct sockaddr_un *)0)->sun_path) ||
                tokens[5][0] != '/') {
                free(owned_line);
                errno = EINVAL;
                goto out_file;
            }
            if (parse_id(tokens[1], UINT32_MAX, &endpoint) < 0 || endpoint == 0) {
                free(owned_line);
                errno = EINVAL;
                goto out_file;
            }
            have_uid = strcmp(tokens[3], "-") != 0;
            have_gid = strcmp(tokens[4], "-") != 0;
            if (have_uid != have_gid ||
                (have_uid && (parse_id(tokens[3], (unsigned long)(uid_t)-1,
                    &uid_value) < 0 ||
                 parse_id(tokens[4], (unsigned long)(gid_t)-1, &gid_value) < 0))) {
                free(owned_line);
                errno = EINVAL;
                goto out_file;
            }

            i = config->count++;
            config->lines[i] = owned_line;
            config->argv[i] = calloc(count + 1, sizeof(char *));
            if (config->argv[i] == NULL)
                goto out_file;
            for (size_t j = 0; j < count; j++)
                config->argv[i][j] = tokens[j];
        }
        config->specs[i].name = config->argv[i][0];
        config->specs[i].endpoint = (uint32_t)endpoint;
        config->specs[i].socket_path = config->argv[i][2];
        config->specs[i].program = config->argv[i][5];
        config->specs[i].argv = config->argv[i] + 5;
        config->specs[i].restart_delay_ms = 250;
        config->specs[i].max_restarts = 10;
        if (have_uid) {
            config->specs[i].run_uid = (uid_t)uid_value;
            config->specs[i].run_gid = (gid_t)gid_value;
            config->specs[i].drop_privileges = 1;
        }
    }
    if (ferror(file))
        goto out_file;
    if (config->count == 0) {
        errno = EINVAL;
        goto out_file;
    }
    result = 0;

out_file:
    saved = errno;
    free(line);
    fclose(file);
    errno = saved;
    if (result < 0)
        free_config(config);
    return result;
out_fd:
    saved = errno;
    if (fd >= 0)
        close(fd);
    errno = saved;
    return -1;
}

int
main(int argc, char **argv)
{
    struct microx_service_spec spec;
    struct loaded_config config;
    unsigned long endpoint, uid_value = 0, gid_value = 0;
    int have_uid = 0, have_gid = 0, argi = 4, result;

    if (argc == 3 && strcmp(argv[1], "-c") == 0) {
        if (load_config(argv[2], &config) < 0) {
            perror("microx_supervisord: configuration");
            return 1;
        }
        result = microx_supervisor_run(config.specs, config.count);
        if (result < 0)
            perror("microx_supervisor_run");
        free_config(&config);
        return result < 0 ? 1 : 0;
    }
    if (argc < 5) {
        (void)fprintf(stderr,
            "usage: %s -c config-file\n"
            "       %s <name> <endpoint-id> <socket-path> "
            "[--uid UID --gid GID] <program> [args...]\n",
            argv[0], argv[0]);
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
