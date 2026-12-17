/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 */
#if !defined(__FreeBSD__)
#error "IOBus PCI resource client requires the FreeBSD PCI lease ioctls"
#endif

#include "IOBusPCIResourceClient.h"

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/pciio.h>

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

static int
valid_width(uint32_t width)
{
    return width == 1 || width == 2 || width == 4 || width == 8;
}

int
IOBusPCIResourceOpenFD(struct IOBusPCIResource *resource, int pci_fd,
    uint32_t domain, uint8_t bus, uint8_t device, uint8_t function,
    uint32_t bar, uint32_t access, uint64_t *length)
{
    struct pci_user_lease request;
    struct stat device_stat;
    int fd, flags, saved;

    if (resource == NULL || pci_fd < 0 || length == NULL ||
        device > 31 || function > 7 || bar >= 6 ||
        (access != IOBUS_PCI_RESOURCE_READ_ONLY &&
         access != IOBUS_PCI_RESOURCE_READ_WRITE)) {
        errno = EINVAL;
        return -1;
    }
    resource->fd = -1;
    resource->lease_id = 0;
    resource->length = 0;
    flags = fcntl(pci_fd, F_GETFL);
    if (flags < 0)
        return -1;
    if ((flags & O_ACCMODE) != O_RDWR) {
        errno = EBADF;
        return -1;
    }
    fd = fcntl(pci_fd, F_DUPFD_CLOEXEC, 3);
    if (fd < 0)
        return -1;
    if (fstat(fd, &device_stat) < 0) {
        saved = errno;
        close(fd);
        errno = saved;
        return -1;
    }
    if (!S_ISCHR(device_stat.st_mode)) {
        close(fd);
        errno = ENODEV;
        return -1;
    }

    memset(&request, 0, sizeof(request));
    request.pul_sel.pc_domain = domain;
    request.pul_sel.pc_bus = bus;
    request.pul_sel.pc_dev = device;
    request.pul_sel.pc_func = function;
    request.pul_bar = bar;
    if (access == IOBUS_PCI_RESOURCE_READ_WRITE)
        request.pul_flags = PCI_USER_LEASE_WRITE;
    if (ioctl(fd, PCIOCUSERLEASE, &request) < 0) {
        saved = errno;
        close(fd);
        errno = saved;
        return -1;
    }
    if (request.pul_id == 0 || request.pul_length == 0) {
        close(fd);
        errno = EPROTO;
        return -1;
    }
    resource->fd = fd;
    resource->lease_id = request.pul_id;
    resource->length = request.pul_length;
    *length = request.pul_length;
    return 0;
}

int
IOBusPCIResourceOpen(struct IOBusPCIResource *resource,
    const char *device_path, uint32_t domain, uint8_t bus, uint8_t device,
    uint8_t function, uint32_t bar, uint32_t access, uint64_t *length)
{
    int fd, result, saved;

    if (device_path == NULL) {
        errno = EINVAL;
        return -1;
    }
    fd = open(device_path, O_RDWR | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
        return -1;
    result = IOBusPCIResourceOpenFD(resource, fd, domain, bus, device,
        function, bar, access, length);
    saved = errno;
    close(fd);
    errno = saved;
    return result;
}

int
IOBusPCIResourceRead(struct IOBusPCIResource *resource,
    uint64_t offset, uint32_t width, uint64_t *value)
{
    struct pci_user_bar_io request;

    if (resource == NULL || value == NULL || resource->fd < 0 ||
        resource->lease_id == 0 || !valid_width(width)) {
        errno = EINVAL;
        return -1;
    }
    memset(&request, 0, sizeof(request));
    request.pubi_lease_id = resource->lease_id;
    request.pubi_offset = offset;
    request.pubi_width = width;
    request.pubi_op = PCIBARIO_READ;
    if (ioctl(resource->fd, PCIOCUSERBARIO, &request) < 0)
        return -1;
    *value = request.pubi_value;
    return 0;
}

int
IOBusPCIResourceWrite(struct IOBusPCIResource *resource,
    uint64_t offset, uint32_t width, uint64_t value)
{
    struct pci_user_bar_io request;

    if (resource == NULL || resource->fd < 0 || resource->lease_id == 0 ||
        !valid_width(width)) {
        errno = EINVAL;
        return -1;
    }
    memset(&request, 0, sizeof(request));
    request.pubi_lease_id = resource->lease_id;
    request.pubi_offset = offset;
    request.pubi_width = width;
    request.pubi_value = value;
    request.pubi_op = PCIBARIO_WRITE;
    return ioctl(resource->fd, PCIOCUSERBARIO, &request);
}

int
IOBusPCIResourceClose(struct IOBusPCIResource *resource)
{
    struct pci_user_unlease request;
    int saved;

    if (resource == NULL || resource->fd < 0) {
        errno = EINVAL;
        return -1;
    }
    request.puu_lease_id = resource->lease_id;
    if (resource->lease_id != 0 &&
        ioctl(resource->fd, PCIOCUSERUNLEASE, &request) < 0)
        return -1;
    if (close(resource->fd) < 0) {
        saved = errno;
        resource->fd = -1;
        resource->lease_id = 0;
        resource->length = 0;
        errno = saved;
        return -1;
    }
    resource->fd = -1;
    resource->lease_id = 0;
    resource->length = 0;
    return 0;
}
