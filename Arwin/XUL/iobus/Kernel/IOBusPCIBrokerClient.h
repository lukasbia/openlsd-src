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

#endif
