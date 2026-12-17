/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 *
 * OpenLSD PCI configuration broker. This is a user-space service; it does
 * not map BARs, allocate DMA, or deliver interrupts.
 */
#if !defined(__FreeBSD__)
#error "iobus_pci_broker requires the FreeBSD PCI ioctl interface"
#endif

#define _WITH_GETLINE
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/pciio.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../../../microx/service/microx_service.h"
#include "../../IOBusPCIBrokerProtocol.h"

#define PCI_BROKER_BATCH IOBUS_PCI_MAX_PAGE

struct broker_context {
    int pci_fd;
};

static int
parse_decimal(const char *text, unsigned long maximum, unsigned long *value)
{
    const unsigned char *p;
    char *end;
    unsigned long n;

    if (text == NULL || text[0] == '\0')
        return -1;
    for (p = (const unsigned char *)text; *p != '\0'; p++)
        if (*p < '0' || *p > '9')
            return -1;
    errno = 0;
    n = strtoul(text, &end, 10);
    if (errno != 0 || *end != '\0' || n > maximum)
        return -1;
    *value = n;
    return 0;
}

static int
validate_socket_directory(const char *socket_path, uid_t uid, gid_t gid)
{
    const char *slash = strrchr(socket_path, '/');
    char *directory;
    size_t length;
    struct stat st;
    int fd, saved;

    if (slash == NULL || slash[1] == '\0') {
        errno = EINVAL;
        return -1;
    }
    if (slash == socket_path)
        directory = strdup("/");
    else {
        length = (size_t)(slash - socket_path);
        directory = malloc(length + 1);
        if (directory != NULL) {
            memcpy(directory, socket_path, length);
            directory[length] = '\0';
        }
    }
    if (directory == NULL)
        return -1;
    fd = open(directory, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    saved = errno;
    free(directory);
    if (fd < 0) {
        errno = saved;
        return -1;
    }
    if (fstat(fd, &st) < 0) {
        saved = errno;
        close(fd);
        errno = saved;
        return -1;
    }
    close(fd);
    if (!S_ISDIR(st.st_mode) || st.st_uid != uid || st.st_gid != gid ||
        (st.st_mode & S_IWUSR) == 0 ||
        (st.st_mode & (S_IWGRP | S_IWOTH)) != 0) {
        errno = EACCES;
        return -1;
    }
    return 0;
}

static int
remove_stale_socket(const char *path)
{
    struct sockaddr_un address;
    struct stat before, after;
    socklen_t address_length;
    size_t path_length;
    int fd, saved;

    if (lstat(path, &before) < 0)
        return errno == ENOENT ? 0 : -1;
    if (!S_ISSOCK(before.st_mode) || before.st_uid != geteuid()) {
        errno = EADDRINUSE;
        return -1;
    }
    path_length = strlen(path);
    if (path_length == 0 || path_length >= sizeof(address.sun_path)) {
        errno = ENAMETOOLONG;
        return -1;
    }
    fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (fd < 0)
        return -1;
    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    memcpy(address.sun_path, path, path_length + 1);
    address_length = (socklen_t)(offsetof(struct sockaddr_un, sun_path) +
        path_length + 1);
    if (connect(fd, (struct sockaddr *)&address, address_length) == 0) {
        close(fd);
        errno = EADDRINUSE;
        return -1;
    }
    saved = errno;
    close(fd);
    if (saved != ECONNREFUSED && saved != ENOENT) {
        errno = saved;
        return -1;
    }
    if (lstat(path, &after) < 0)
        return errno == ENOENT ? 0 : -1;
    if (!S_ISSOCK(after.st_mode) || after.st_uid != geteuid() ||
        after.st_dev != before.st_dev || after.st_ino != before.st_ino) {
        errno = EAGAIN;
        return -1;
    }
    if (unlink(path) < 0 && errno != ENOENT)
        return -1;
    return 0;
}

static int
drop_to_service_identity(uid_t uid, gid_t gid)
{
    gid_t groups[1] = { gid };

    if (geteuid() != 0) {
        errno = EPERM;
        return -1;
    }
    if (setgroups(1, groups) < 0 || setgid(gid) < 0 || setuid(uid) < 0)
        return -1;
    if (getuid() != uid || geteuid() != uid ||
        getgid() != gid || getegid() != gid) {
        errno = EPERM;
        return -1;
    }
    return 0;
}

static int
handle_pci_request(uint32_t endpoint, uint64_t request_id,
    const void *input, size_t input_size, void *output, size_t *output_size,
    void *opaque)
{
    struct broker_context *context = opaque;
    struct iobus_pci_request request;
    int encoded;
    (void)endpoint;
    (void)request_id;

    if (IOBusPCIDecodeRequest(input, input_size, &request) < 0)
        return -1;
    if (request.operation == IOBUS_PCI_OP_ENUMERATE) {
        struct pci_conf records[PCI_BROKER_BATCH];
        struct iobus_pci_device devices[PCI_BROKER_BATCH];
        struct pci_conf_io cio;
        size_t i, written;

        if (*output_size < IOBUS_PCI_REPLY_HEADER_SIZE +
            PCI_BROKER_BATCH * IOBUS_PCI_DEVICE_WIRE_SIZE) {
            errno = EMSGSIZE;
            return -1;
        }
        memset(&cio, 0, sizeof(cio));
        memset(records, 0, sizeof(records));
        cio.match_buf_len = (uint32_t)(request.limit * sizeof(records[0]));
        cio.matches = records;
        cio.offset = request.offset;
        cio.generation = request.generation;
        if (ioctl(context->pci_fd, PCIOCGETCONF, &cio) < 0)
            return -1;
        if (cio.status == PCI_GETCONF_LIST_CHANGED) {
            errno = EAGAIN;
            return -1;
        }
        if (cio.status == PCI_GETCONF_ERROR) {
            errno = EINVAL;
            return -1;
        }
        if (cio.status != PCI_GETCONF_MORE_DEVS &&
            cio.status != PCI_GETCONF_LAST_DEVICE) {
            errno = EPROTO;
            return -1;
        }
        if (cio.num_matches > request.limit ||
            cio.num_matches > PCI_BROKER_BATCH) {
            errno = EPROTO;
            return -1;
        }
        memset(devices, 0, sizeof(devices));
        for (i = 0; i < cio.num_matches; i++) {
            const struct pci_conf *source = &records[i];
            struct iobus_pci_device *target = &devices[i];

            target->domain = source->pc_sel.pc_domain;
            target->bus = source->pc_sel.pc_bus;
            target->device = source->pc_sel.pc_dev;
            target->function = source->pc_sel.pc_func;
            target->header_type = source->pc_hdr;
            target->vendor = source->pc_vendor;
            target->product = source->pc_device;
            target->subvendor = source->pc_subvendor;
            target->subproduct = source->pc_subdevice;
            target->class_code = source->pc_class;
            target->subclass = source->pc_subclass;
            target->programming_interface = source->pc_progif;
            target->revision = source->pc_revid;
            target->unit = source->pd_unit > UINT32_MAX ? 0 :
                (uint32_t)source->pd_unit;
            memcpy(target->name, source->pd_name, sizeof(target->name) - 1);
        }
        if (IOBusPCIEncodeEnumeration(output, *output_size, devices,
            cio.num_matches, cio.offset, cio.generation,
            cio.status == PCI_GETCONF_LAST_DEVICE, &written) < 0)
            return -1;
        *output_size = written;
        return 0;
    }
    if (request.operation == IOBUS_PCI_OP_READ_CONFIG) {
        struct pci_io io;

        memset(&io, 0, sizeof(io));
        io.pi_sel.pc_domain = request.domain;
        io.pi_sel.pc_bus = request.bus;
        io.pi_sel.pc_dev = request.device;
        io.pi_sel.pc_func = request.function;
        io.pi_reg = request.reg;
        io.pi_width = request.width;
        if (ioctl(context->pci_fd, PCIOCREAD, &io) < 0)
            return -1;
        if (*output_size < 12) {
            errno = EMSGSIZE;
            return -1;
        }
        if (IOBusPCIEncodeConfigValue(output, *output_size, io.pi_data) < 0)
            return -1;
        *output_size = 12;
        return 0;
    }
    if (request.operation == IOBUS_PCI_OP_LEASE_BAR) {
        struct pci_user_lease lease;

        if (*output_size < 24) {
            errno = EMSGSIZE;
            return -1;
        }
        memset(&lease, 0, sizeof(lease));
        lease.pul_sel.pc_domain = request.domain;
        lease.pul_sel.pc_bus = request.bus;
        lease.pul_sel.pc_dev = request.device;
        lease.pul_sel.pc_func = request.function;
        lease.pul_bar = request.reg;
        if (request.flags != 0)
            lease.pul_flags = PCI_USER_LEASE_WRITE;
        if (ioctl(context->pci_fd, PCIOCUSERLEASE, &lease) < 0)
            return -1;
        encoded = IOBusPCIEncodeLease(output, *output_size,
            lease.pul_id, lease.pul_length);
        if (encoded < 0)
            return -1;
        *output_size = (size_t)encoded;
        return 0;
    }
    if (request.operation == IOBUS_PCI_OP_UNLEASE_BAR) {
        struct pci_user_unlease unlease;

        if (*output_size < 8) {
            errno = EMSGSIZE;
            return -1;
        }
        unlease.puu_lease_id = request.lease_id;
        if (ioctl(context->pci_fd, PCIOCUSERUNLEASE, &unlease) < 0)
            return -1;
        encoded = IOBusPCIEncodeUnlease(output, *output_size);
        if (encoded < 0)
            return -1;
        *output_size = (size_t)encoded;
        return 0;
    }
    if (request.operation == IOBUS_PCI_OP_BAR_IO) {
        struct pci_user_bar_io bar_io;

        if (*output_size < 24) {
            errno = EMSGSIZE;
            return -1;
        }
        memset(&bar_io, 0, sizeof(bar_io));
        bar_io.pubi_lease_id = request.lease_id;
        bar_io.pubi_offset = request.offset;
        bar_io.pubi_width = request.width;
        bar_io.pubi_value = request.value;
        bar_io.pubi_op = request.flags == IOBUS_PCI_BAR_READ ?
            PCIBARIO_READ : PCIBARIO_WRITE;
        if (ioctl(context->pci_fd, PCIOCUSERBARIO, &bar_io) < 0)
            return -1;
        encoded = IOBusPCIEncodeBarValue(output,
            *output_size, bar_io.pubi_value);
        if (encoded < 0)
            return -1;
        *output_size = (size_t)encoded;
        return 0;
    }
    errno = ENOTSUP;
    return -1;
}

int
main(int argc, char **argv)
{
    struct broker_context context;
    struct stat device_stat;
    unsigned long endpoint_value, uid_value, gid_value;
    uid_t service_uid;
    gid_t service_gid;

    if (argc != 5 ||
        parse_decimal(argv[2], UINT32_MAX, &endpoint_value) < 0 ||
        parse_decimal(argv[3], (unsigned long)(uid_t)-1, &uid_value) < 0 ||
        parse_decimal(argv[4], (unsigned long)(gid_t)-1, &gid_value) < 0 ||
        endpoint_value != IOBUS_PCI_ENDPOINT || uid_value == 0 ||
        gid_value == 0) {
        fprintf(stderr, "usage: %s SOCKET %u UID GID\n", argv[0],
            IOBUS_PCI_ENDPOINT);
        return 64;
    }
    service_uid = (uid_t)uid_value;
    service_gid = (gid_t)gid_value;
    if (validate_socket_directory(argv[1], service_uid, service_gid) < 0) {
        perror("validate IOBus socket directory");
        return 1;
    }
    if (geteuid() != 0) {
        fprintf(stderr, "iobus_pci_broker must start as root to open /dev/pci\n");
        return 1;
    }
    context.pci_fd = open("/dev/pci", O_RDWR | O_CLOEXEC | O_NOFOLLOW);
    if (context.pci_fd < 0) {
        perror("open /dev/pci");
        return 1;
    }
    if (fstat(context.pci_fd, &device_stat) < 0 ||
        !S_ISCHR(device_stat.st_mode)) {
        perror("/dev/pci is not a character device");
        close(context.pci_fd);
        return 1;
    }
    /*
     * The privileged descriptor stays private to this process. After dropping
     * credentials, the exposed operations are bounded PCI enumeration,
     * config reads, and per-open BAR leases. Raw config writes, BAR mappings,
     * DMA, and interrupt operations are not exposed.
     */
    if (drop_to_service_identity(service_uid, service_gid) < 0) {
        perror("drop IOBus broker privileges");
        close(context.pci_fd);
        return 1;
    }
    if (remove_stale_socket(argv[1]) < 0) {
        perror("remove stale IOBus socket");
        close(context.pci_fd);
        return 1;
    }
    if (microx_service_serve(argv[1], (uint32_t)endpoint_value,
        handle_pci_request, &context) < 0) {
        perror("serve IOBus PCI broker");
        close(context.pci_fd);
        return 1;
    }
    close(context.pci_fd);
    return 0;
}
