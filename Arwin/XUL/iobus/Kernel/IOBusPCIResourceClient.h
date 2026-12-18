/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 *
 * User-space wrapper for per-open PCI BAR leases. Driver services normally
 * use the inherited descriptor supplied by iobus_pci_driver_exec.
 */
#ifndef IOBUS_PCI_RESOURCE_CLIENT_H
#define IOBUS_PCI_RESOURCE_CLIENT_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/pciio.h>

struct IOBusPCIResource {
    int fd;
    uint64_t lease_id;
    uint64_t length;
};

/* Initialize before the first Open/OpenFD call; active handles cannot reopen. */
#define IOBUS_PCI_RESOURCE_INITIALIZER { -1, 0, 0 }

void IOBusPCIResourceInit(struct IOBusPCIResource *resource);

#define IOBUS_PCI_RESOURCE_READ_ONLY 0u
#define IOBUS_PCI_RESOURCE_READ_WRITE 1u

int IOBusPCIResourceOpenFD(struct IOBusPCIResource *resource,
    int pci_fd, uint32_t domain, uint8_t bus, uint8_t device,
    uint8_t function, uint32_t bar, uint32_t access, uint64_t *length);
int IOBusPCIResourceEnumerate(int pci_fd, struct pci_conf *records,
    size_t capacity, uint32_t offset, uint32_t generation, size_t *count,
    uint32_t *next_offset, uint32_t *next_generation, int *done);
int IOBusPCIResourceReadConfig(int pci_fd, uint32_t domain, uint8_t bus,
    uint8_t device, uint8_t function, uint16_t reg, uint8_t width,
    uint32_t *value);
int IOBusPCIResourceOpen(struct IOBusPCIResource *resource,
    const char *device_path, uint32_t domain, uint8_t bus, uint8_t device,
    uint8_t function, uint32_t bar, uint32_t access, uint64_t *length);
int IOBusPCIResourceRead(struct IOBusPCIResource *resource,
    uint64_t offset, uint32_t width, uint64_t *value);
int IOBusPCIResourceWrite(struct IOBusPCIResource *resource,
    uint64_t offset, uint32_t width, uint64_t value);
/* On unlease failure, Close returns -1 and preserves the live handle so the
 * caller can retry.  The resource is cleared only after successful cleanup. */
int IOBusPCIResourceClose(struct IOBusPCIResource *resource);

#endif
