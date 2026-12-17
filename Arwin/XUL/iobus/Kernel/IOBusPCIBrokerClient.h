/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 */
#ifndef IOBUS_PCI_BROKER_CLIENT_H
#define IOBUS_PCI_BROKER_CLIENT_H

#include "IOBusPCIBrokerProtocol.h"

int IOBusPCIBrokerEnumerate(const char *socket_path, uint32_t offset,
    uint32_t generation, uint32_t limit, struct iobus_pci_device *devices,
    size_t capacity, size_t *count, uint32_t *next_offset,
    uint32_t *next_generation, int *done, int timeout_ms);
int IOBusPCIBrokerReadConfig(const char *socket_path, uint32_t domain,
    uint8_t bus, uint8_t device, uint8_t function, uint16_t reg,
    uint8_t width, uint32_t *value, int timeout_ms);
int IOBusPCIBrokerLeaseBar(const char *socket_path, uint32_t domain,
    uint8_t bus, uint8_t device, uint8_t function, uint32_t bar,
    int write_access, uint64_t *lease_id, uint64_t *length, int timeout_ms);
int IOBusPCIBrokerUnleaseBar(const char *socket_path, uint64_t lease_id,
    int timeout_ms);
int IOBusPCIBrokerReadBar(const char *socket_path, uint64_t lease_id,
    uint64_t offset, uint32_t width, uint64_t *value, int timeout_ms);
int IOBusPCIBrokerWriteBar(const char *socket_path, uint64_t lease_id,
    uint64_t offset, uint32_t width, uint64_t value, int timeout_ms);

#endif
