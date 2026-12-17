/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 *
 * OpenLSD IOBus PCI broker wire ABI. This file is an OpenLSD addition.
 */
#ifndef IOBUS_PCI_BROKER_PROTOCOL_H
#define IOBUS_PCI_BROKER_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define IOBUS_PCI_ENDPOINT       1337u
#define IOBUS_PCI_PROTOCOL_VERSION 1u
#define IOBUS_PCI_REQUEST_SIZE   32u
#define IOBUS_PCI_REPLY_HEADER_SIZE 20u
#define IOBUS_PCI_DEVICE_WIRE_SIZE 40u
#define IOBUS_PCI_MAX_PAGE       128u

#define IOBUS_PCI_OP_ENUMERATE   1u
#define IOBUS_PCI_OP_READ_CONFIG 2u
#define IOBUS_PCI_REPLY_DONE     0x00000001u

struct iobus_pci_request {
    uint16_t operation;
    uint32_t domain;
    uint8_t bus;
    uint8_t device;
    uint8_t function;
    uint8_t width;
    uint16_t reg;
    uint32_t offset;
    uint32_t generation;
    uint32_t limit;
};

struct iobus_pci_device {
    uint32_t domain;
    uint8_t bus, device, function, header_type;
    uint16_t vendor, product, subvendor, subproduct;
    uint8_t class_code, subclass, programming_interface, revision;
    uint32_t unit;
    char name[17];
};

int IOBusPCIDecodeRequest(const void *, size_t, struct iobus_pci_request *);
int IOBusPCIEncodeRequest(void *, size_t, const struct iobus_pci_request *);
int IOBusPCIEncodeEnumeration(void *, size_t,
    const struct iobus_pci_device *, size_t, uint32_t, uint32_t, int,
    size_t *);
int IOBusPCIDecodeEnumeration(const void *, size_t,
    struct iobus_pci_device *, size_t, size_t *, uint32_t *, uint32_t *, int *);
int IOBusPCIEncodeConfigValue(void *, size_t, uint32_t);
int IOBusPCIDecodeConfigValue(const void *, size_t, uint32_t *);

#endif
