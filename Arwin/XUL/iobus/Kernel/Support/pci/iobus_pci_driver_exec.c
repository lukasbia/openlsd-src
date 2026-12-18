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
#include <sys/ioctl.h>
#include <stdint.h>

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int
parse_number(const char *text, unsigned long maximum, int allow_zero,
    unsigned long *value)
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
    if (errno != 0 || *end != '\0' || number > maximum ||
        (!allow_zero && number == 0))
        return -1;
    *value = number;
    return 0;
}

static int
parse_id(const char *text, unsigned long maximum, unsigned long *value)
{
    return parse_number(text, maximum, 0, value);
}

int
main(int argc, char **argv)
{
    struct stat device_stat;
    struct pci_user_bind bind_request;
    cap_ioctl_t allowed_ioctls[] = {
        PCIOCGETCONF,
        PCIOCREAD,
        PCIOCUSERLEASE,
        PCIOCUSERUNLEASE,
        PCIOCUSERBARIO
    };
    unsigned long uid_value, gid_value, domain_value, bus_value;
    unsigned long device_value, function_value, bar_mask_value;
    uid_t target_uid;
    gid_t target_gid;
    char domain_text[16], bus_text[4], device_text[4];
    char function_text[4], bar_mask_text[4];
    int pci_fd, saved;

    if (argc < 9 ||
        parse_id(argv[1], UINT32_MAX, &uid_value) < 0 ||
        parse_id(argv[2], UINT32_MAX, &gid_value) < 0 ||
        parse_number(argv[3], UINT32_MAX, 1, &domain_value) < 0 ||
        parse_number(argv[4], UINT8_MAX, 1, &bus_value) < 0 ||
        parse_number(argv[5], 31, 1, &device_value) < 0 ||
        parse_number(argv[6], 7, 1, &function_value) < 0 ||
        parse_number(argv[7], 0x3f, 0, &bar_mask_value) < 0) {
        fprintf(stderr,
            "usage: %s UID GID DOMAIN BUS DEVICE FUNCTION BAR_MASK DRIVER [ARG ...]\n",
            argv[0]);
        return 64;
    }
    if (argv[8][0] != '/') {
        fprintf(stderr, "driver executable path must be absolute\n");
        return 64;
    }
    if (getuid() != 0 || geteuid() != 0) {
        fprintf(stderr, "iobus_pci_driver_exec must be launched by root\n");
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
     * Bind this open file to the requested PCI function and BAR mask before
     * the service identity is applied.  The binding ioctl is deliberately
     * excluded from the delegated descriptor's later ioctl allowlist.
     */
    memset(&bind_request, 0, sizeof(bind_request));
    bind_request.pub_sel.pc_domain = (uint32_t)domain_value;
    bind_request.pub_sel.pc_bus = (uint8_t)bus_value;
    bind_request.pub_sel.pc_dev = (uint8_t)device_value;
    bind_request.pub_sel.pc_func = (uint8_t)function_value;
    bind_request.pub_uid = (uint32_t)target_uid;
    bind_request.pub_bar_mask = (uint32_t)bar_mask_value;
    if (ioctl(3, PCIOCUSERBIND, &bind_request) < 0) {
        perror("bind /dev/pci to driver device");
        close(3);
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
    /*
     * The resource client needs fstat(), F_GETFL, and F_DUPFD_CLOEXEC.
     * Do not delegate read, write, seek, or mmap rights on /dev/pci.
     */
    {
        cap_rights_t rights;

        cap_rights_init(&rights, CAP_IOCTL, CAP_FCNTL, CAP_FSTAT);
        if (cap_rights_limit(3, &rights) < 0) {
            perror("limit /dev/pci descriptor rights");
            close(3);
            return 1;
        }
    }

    /* Do not pass unrelated descriptors into the unprivileged driver. */
    closefrom(4);
    (void)snprintf(domain_text, sizeof(domain_text), "%lu", domain_value);
    (void)snprintf(bus_text, sizeof(bus_text), "%lu", bus_value);
    (void)snprintf(device_text, sizeof(device_text), "%lu", device_value);
    (void)snprintf(function_text, sizeof(function_text), "%lu", function_value);
    (void)snprintf(bar_mask_text, sizeof(bar_mask_text), "%lu", bar_mask_value);
    if (setenv("IOBUS_PCI_FD", "3", 1) < 0 ||
        setenv("IOBUS_PCI_DOMAIN", domain_text, 1) < 0 ||
        setenv("IOBUS_PCI_BUS", bus_text, 1) < 0 ||
        setenv("IOBUS_PCI_DEVICE", device_text, 1) < 0 ||
        setenv("IOBUS_PCI_FUNCTION", function_text, 1) < 0 ||
        setenv("IOBUS_PCI_BAR_MASK", bar_mask_text, 1) < 0) {
        perror("set IOBus descriptor policy environment");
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

    execv(argv[8], &argv[8]);
    perror("exec user-space driver");
    return 127;
}
