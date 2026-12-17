/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 */
#include "IOBusPCIBrokerClient.h"
#include "../../microx/service/microx_service.h"

#include <errno.h>
#include <stdint.h>

int
IOBusPCIBrokerEnumerate(const char *socket_path, uint32_t offset,
    uint32_t generation, uint32_t limit, struct iobus_pci_device *devices,
    size_t capacity, size_t *count, uint32_t *next_offset,
    uint32_t *next_generation, int *done, int timeout_ms)
{
    struct iobus_pci_request request = {
        .operation = IOBUS_PCI_OP_ENUMERATE,
        .offset = offset,
        .generation = generation,
        .limit = limit
    };
    uint8_t request_wire[IOBUS_PCI_REQUEST_SIZE];
    uint8_t reply_wire[IOBUS_PCI_REPLY_HEADER_SIZE +
        IOBUS_PCI_MAX_PAGE * IOBUS_PCI_DEVICE_WIRE_SIZE];
    size_t reply_size = sizeof(reply_wire);

    if (IOBusPCIEncodeRequest(request_wire, sizeof(request_wire), &request) < 0)
        return -1;
    if (microx_call(socket_path, IOBUS_PCI_ENDPOINT, request_wire,
        sizeof(request_wire), reply_wire, &reply_size, timeout_ms) < 0)
        return -1;
    if (IOBusPCIDecodeEnumeration(reply_wire, reply_size, devices,
        capacity, count, next_offset, next_generation, done) < 0)
        return -1;
    if (!*done && *next_offset <= offset) {
        errno = EPROTO;
        return -1;
    }
    return 0;
}

int
IOBusPCIBrokerReadConfig(const char *socket_path, uint32_t domain,
    uint8_t bus, uint8_t device, uint8_t function, uint16_t reg,
    uint8_t width, uint32_t *value, int timeout_ms)
{
    struct iobus_pci_request request = {
        .operation = IOBUS_PCI_OP_READ_CONFIG,
        .domain = domain,
        .bus = bus,
        .device = device,
        .function = function,
        .width = width,
        .reg = reg
    };
    uint8_t request_wire[IOBUS_PCI_REQUEST_SIZE];
    uint8_t reply_wire[12];
    size_t reply_size = sizeof(reply_wire);

    if (value == NULL) {
        errno = EINVAL;
        return -1;
    }
    if (IOBusPCIEncodeRequest(request_wire, sizeof(request_wire), &request) < 0)
        return -1;
    if (microx_call(socket_path, IOBUS_PCI_ENDPOINT, request_wire,
        sizeof(request_wire), reply_wire, &reply_size, timeout_ms) < 0)
        return -1;
    return IOBusPCIDecodeConfigValue(reply_wire, reply_size, value);
}


