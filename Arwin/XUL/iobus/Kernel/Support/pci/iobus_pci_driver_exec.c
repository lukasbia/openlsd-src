/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 *
 * Privileged launcher for an isolated user-space PCI driver service.
 * It opens /dev/pci, reserves descriptor 3 across exec, then drops all
 * credentials before starting the driver. Kernel per-open leases are thus
 * released automatically when the driver process exits or is killed.
 */
#if !defined(__FreeBSD__)
#error "iobus_pci_driver_exec requires the FreeBSD PCI lease interface"
#endif

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/capsicum.h>
#include <sys/pciio.h>

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int
parse_id(const char *text, unsigned long maximum, unsigned long *value)
{
    const unsigned char *p;
    char *end;
    unsigned long number;

    if (text == NULL || text[0] == '\0')
        return -1;
    for (p = (const unsigned char *)text; *p != '\0'; p++) {
        if (*p < '0' || *p > '9')
            return -1;
    }
    errno = 0;
    number = strtoul(text, &end, 10);
    if (errno != 0 || *end != '\0' || number == 0 || number > maximum)
        return -1;
    *value = number;
    return 0;
}

int
main(int argc, char **argv)
{
    struct stat device_stat;
    cap_ioctl_t allowed_ioctls[] = {
        PCIOCGETCONF,
        PCIOCREAD,
        PCIOCUSERLEASE,
        PCIOCUSERUNLEASE,
        PCIOCUSERBARIO
    };
    unsigned long uid_value, gid_value;
    uid_t target_uid;
    gid_t target_gid;
    int pci_fd, saved;

    if (argc < 4 ||
        parse_id(argv[1], (unsigned long)(uid_t)-1, &uid_value) < 0 ||
        parse_id(argv[2], (unsigned long)(gid_t)-1, &gid_value) < 0) {
        fprintf(stderr, "usage: %s UID GID DRIVER [ARG ...]\n", argv[0]);
        return 64;
    }
    if (geteuid() != 0) {
        fprintf(stderr, "iobus_pci_driver_exec must start as root\n");
        return 1;
    }
    target_uid = (uid_t)uid_value;
    target_gid = (gid_t)gid_value;

    /* Do not pass privileged launcher environment into the driver service. */
    if (clearenv() < 0) {
        perror("clear launcher environment");
        return 1;
    }

    pci_fd = open("/dev/pci", O_RDWR | O_CLOEXEC | O_NOFOLLOW);
    if (pci_fd < 0) {
        perror("open /dev/pci");
        return 1;
    }
    if (fstat(pci_fd, &device_stat) < 0) {
        saved = errno;
        close(pci_fd);
        errno = saved;
        perror("stat /dev/pci");
        return 1;
    }
    if (!S_ISCHR(device_stat.st_mode)) {
        close(pci_fd);
        errno = ENODEV;
        perror("/dev/pci is not a character device");
        return 1;
    }
    if (pci_fd != 3) {
        if (dup2(pci_fd, 3) < 0) {
            saved = errno;
            close(pci_fd);
            errno = saved;
            perror("duplicate /dev/pci descriptor");
            return 1;
        }
        close(pci_fd);
    } else if (fcntl(pci_fd, F_SETFD, 0) < 0) {
        perror("clear close-on-exec on /dev/pci");
        close(pci_fd);
        return 1;
    }

    /*
     * Restrict the inherited descriptor to the exact discovery and leased
     * BAR operations used by IOBusPCIResourceClient.  In particular, raw
     * PCI configuration writes and legacy BAR mappings are not delegated.
     */
    if (cap_ioctls_limit(3, allowed_ioctls,
        sizeof(allowed_ioctls) / sizeof(allowed_ioctls[0])) < 0) {
        perror("limit /dev/pci ioctls");
        close(3);
        return 1;
    }

    /* Do not pass unrelated descriptors into the unprivileged driver. */
    closefrom(4);
    if (setenv("IOBUS_PCI_FD", "3", 1) < 0) {
        perror("set IOBus descriptor environment");
        close(3);
        return 1;
    }
    if (setgroups(0, NULL) < 0 || setgid(target_gid) < 0 ||
        setuid(target_uid) < 0) {
        perror("drop driver service credentials");
        close(3);
        return 1;
    }
    if (getuid() != target_uid || geteuid() != target_uid ||
        getgid() != target_gid || getegid() != target_gid) {
        fprintf(stderr, "failed to verify dropped driver credentials\n");
        close(3);
        return 1;
    }

    execv(argv[3], &argv[3]);
    perror("exec user-space driver");
    return 127;
}
