/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 */
#include "IOBusPCIBrokerProtocol.h"

#include <errno.h>
#include <string.h>

static uint16_t
get16(const uint8_t *p)
{
    return ((uint16_t)p[0] << 8) | p[1];
}

static uint32_t
get32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
        ((uint32_t)p[2] << 8) | p[3];
}

static void
put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void
put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint64_t
get64(const uint8_t *p)
{
    return ((uint64_t)get32(p) << 32) | get32(p + 4);
}

static void
put64(uint8_t *p, uint64_t v)
{
    put32(p, (uint32_t)(v >> 32));
    put32(p + 4, (uint32_t)v);
}

static int
valid_bdf(const struct iobus_pci_request *r)
{
    return r->domain <= 65535u && r->device <= 31u && r->function <= 7u;
}

int
IOBusPCIDecodeRequest(const void *buffer, size_t size,
    struct iobus_pci_request *request)
{
    const uint8_t *p = buffer;

    if (p == NULL || request == NULL || size != IOBUS_PCI_REQUEST_SIZE) {
        errno = EINVAL;
        return -1;
    }
    if (get16(p) != IOBUS_PCI_PROTOCOL_VERSION || get16(p + 14) != 0 ||
        get32(p + 36) != 0) {
        errno = EPROTO;
        return -1;
    }
    memset(request, 0, sizeof(*request));
    request->operation = get16(p + 2);
    request->domain = get32(p + 4);
    request->bus = p[8];
    request->device = p[9];
    request->function = p[10];
    request->width = p[11];
    request->reg = get16(p + 12);
    request->offset = get64(p + 16);
    request->generation = get32(p + 24);
    request->limit = get32(p + 28);
    request->flags = get32(p + 32);
    request->lease_id = get64(p + 40);
    request->value = get64(p + 48);

    if (request->operation == IOBUS_PCI_OP_ENUMERATE) {
        if (request->domain != 0 || request->bus != 0 ||
            request->device != 0 || request->function != 0 ||
            request->width != 0 || request->reg != 0 ||
            request->offset > UINT32_MAX || request->flags != 0 ||
            request->lease_id != 0 || request->value != 0 ||
            request->limit == 0 || request->limit > IOBUS_PCI_MAX_PAGE) {
            errno = EINVAL;
            return -1;
        }
    } else if (request->operation == IOBUS_PCI_OP_READ_CONFIG) {
        if (!valid_bdf(request) || request->width == 0 ||
            (request->width != 1 && request->width != 2 &&
             request->width != 4) ||
            (request->reg & (request->width - 1)) != 0 ||
            request->reg + request->width > 256 ||
            request->offset != 0 || request->generation != 0 ||
            request->limit != 0 || request->flags != 0 ||
            request->lease_id != 0 || request->value != 0) {
            errno = EINVAL;
            return -1;
        }
    } else if (request->operation == IOBUS_PCI_OP_LEASE_BAR) {
        if (!valid_bdf(request) || request->reg > 5 ||
            request->width != 0 || request->offset != 0 ||
            request->generation != 0 || request->limit != 0 ||
            (request->flags & ~1u) != 0 ||
            request->lease_id != 0 || request->value != 0) {
            errno = EINVAL;
            return -1;
        }
    } else if (request->operation == IOBUS_PCI_OP_UNLEASE_BAR) {
        if (request->domain != 0 || request->bus != 0 ||
            request->device != 0 || request->function != 0 ||
            request->width != 0 || request->reg != 0 ||
            request->offset != 0 || request->generation != 0 ||
            request->limit != 0 || request->flags != 0 ||
            request->lease_id == 0 || request->value != 0) {
            errno = EINVAL;
            return -1;
        }
    } else if (request->operation == IOBUS_PCI_OP_BAR_IO) {
        if (request->domain != 0 || request->bus != 0 ||
            request->device != 0 || request->function != 0 ||
            request->reg != 0 || request->generation != 0 ||
            request->limit != 0 || request->lease_id == 0 ||
            (request->width != 1 && request->width != 2 &&
             request->width != 4 && request->width != 8) ||
            (request->flags != IOBUS_PCI_BAR_READ &&
             request->flags != IOBUS_PCI_BAR_WRITE) ||
            (request->offset & (request->width - 1)) != 0 ||
            request->offset > UINT64_MAX - request->width ||
            (request->flags == IOBUS_PCI_BAR_READ && request->value != 0)) {
            errno = EINVAL;
            return -1;
        }
    } else {
        errno = ENOTSUP;
        return -1;
    }
    return 0;
}

int
IOBusPCIEncodeRequest(void *buffer, size_t size,
    const struct iobus_pci_request *request)
{
    uint8_t *p = buffer;
    struct iobus_pci_request checked;
    uint8_t temporary[IOBUS_PCI_REQUEST_SIZE];

    if (buffer == NULL || request == NULL || size < IOBUS_PCI_REQUEST_SIZE) {
        errno = EINVAL;
        return -1;
    }
    memset(temporary, 0, sizeof(temporary));
    put16(temporary, IOBUS_PCI_PROTOCOL_VERSION);
    put16(temporary + 2, request->operation);
    put32(temporary + 4, request->domain);
    temporary[8] = request->bus;
    temporary[9] = request->device;
    temporary[10] = request->function;
    temporary[11] = request->width;
    put16(temporary + 12, request->reg);
    put64(temporary + 16, request->offset);
    put32(temporary + 24, request->generation);
    put32(temporary + 28, request->limit);
    put32(temporary + 32, request->flags);
    put64(temporary + 40, request->lease_id);
    put64(temporary + 48, request->value);
    if (IOBusPCIDecodeRequest(temporary, sizeof(temporary), &checked) < 0)
        return -1;
    memcpy(p, temporary, sizeof(temporary));
    return (int)sizeof(temporary);
}

int
IOBusPCIEncodeEnumeration(void *buffer, size_t capacity,
    const struct iobus_pci_device *devices, size_t count,
    uint32_t next_offset, uint32_t generation, int done, size_t *written)
{
    uint8_t *p = buffer;
    size_t i, required;

    if (buffer == NULL || written == NULL ||
        (count != 0 && devices == NULL) || count > IOBUS_PCI_MAX_PAGE) {
        errno = EINVAL;
        return -1;
    }
    required = IOBUS_PCI_REPLY_HEADER_SIZE +
        count * IOBUS_PCI_DEVICE_WIRE_SIZE;
    if (capacity < required) {
        errno = EMSGSIZE;
        return -1;
    }
    memset(p, 0, required);
    put16(p, IOBUS_PCI_PROTOCOL_VERSION);
    put16(p + 2, IOBUS_PCI_OP_ENUMERATE);
    put32(p + 4, (uint32_t)count);
    put32(p + 8, next_offset);
    put32(p + 12, generation);
    put32(p + 16, done ? IOBUS_PCI_REPLY_DONE : 0);
    for (i = 0; i < count; i++) {
        uint8_t *e = p + IOBUS_PCI_REPLY_HEADER_SIZE +
            i * IOBUS_PCI_DEVICE_WIRE_SIZE;
        const struct iobus_pci_device *d = &devices[i];

        put32(e, d->domain);
        e[4] = d->bus;
        e[5] = d->device;
        e[6] = d->function;
        e[7] = d->header_type;
        put16(e + 8, d->vendor);
        put16(e + 10, d->product);
        put16(e + 12, d->subvendor);
        put16(e + 14, d->subproduct);
        e[16] = d->class_code;
        e[17] = d->subclass;
        e[18] = d->programming_interface;
        e[19] = d->revision;
        put32(e + 20, d->unit);
        memcpy(e + 24, d->name, 16);
    }
    *written = required;
    return 0;
}

int
IOBusPCIDecodeEnumeration(const void *buffer, size_t size,
    struct iobus_pci_device *devices, size_t capacity, size_t *count,
    uint32_t *next_offset, uint32_t *generation, int *done)
{
    const uint8_t *p = buffer;
    uint32_t n, flags;
    size_t i, required;

    if (p == NULL || count == NULL || next_offset == NULL ||
        generation == NULL || done == NULL ||
        size < IOBUS_PCI_REPLY_HEADER_SIZE) {
        errno = EINVAL;
        return -1;
    }
    if (get16(p) != IOBUS_PCI_PROTOCOL_VERSION ||
        get16(p + 2) != IOBUS_PCI_OP_ENUMERATE) {
        errno = EPROTO;
        return -1;
    }
    n = get32(p + 4);
    flags = get32(p + 16);
    if (n > IOBUS_PCI_MAX_PAGE || (flags & ~IOBUS_PCI_REPLY_DONE) != 0) {
        errno = EPROTO;
        return -1;
    }
    required = IOBUS_PCI_REPLY_HEADER_SIZE +
        (size_t)n * IOBUS_PCI_DEVICE_WIRE_SIZE;
    if (size != required || capacity < n || (n != 0 && devices == NULL)) {
        errno = EMSGSIZE;
        return -1;
    }
    for (i = 0; i < n; i++) {
        const uint8_t *e = p + IOBUS_PCI_REPLY_HEADER_SIZE +
            i * IOBUS_PCI_DEVICE_WIRE_SIZE;
        struct iobus_pci_device *d = &devices[i];

        memset(d, 0, sizeof(*d));
        d->domain = get32(e);
        d->bus = e[4];
        d->device = e[5];
        d->function = e[6];
        d->header_type = e[7];
        d->vendor = get16(e + 8);
        d->product = get16(e + 10);
        d->subvendor = get16(e + 12);
        d->subproduct = get16(e + 14);
        d->class_code = e[16];
        d->subclass = e[17];
        d->programming_interface = e[18];
        d->revision = e[19];
        d->unit = get32(e + 20);
        memcpy(d->name, e + 24, 16);
        d->name[16] = '\0';
    }
    *count = n;
    *next_offset = get32(p + 8);
    *generation = get32(p + 12);
    *done = (flags & IOBUS_PCI_REPLY_DONE) != 0;
    return 0;
}

int
IOBusPCIEncodeConfigValue(void *buffer, size_t size, uint32_t value)
{
    uint8_t *p = buffer;

    if (p == NULL || size < 12) {
        errno = EINVAL;
        return -1;
    }
    memset(p, 0, 12);
    put16(p, IOBUS_PCI_PROTOCOL_VERSION);
    put16(p + 2, IOBUS_PCI_OP_READ_CONFIG);
    put32(p + 4, value);
    return 12;
}

int
IOBusPCIDecodeConfigValue(const void *buffer, size_t size, uint32_t *value)
{
    const uint8_t *p = buffer;

    if (p == NULL || value == NULL || size != 12 ||
        get16(p) != IOBUS_PCI_PROTOCOL_VERSION ||
        get16(p + 2) != IOBUS_PCI_OP_READ_CONFIG || get32(p + 8) != 0) {
        errno = EPROTO;
        return -1;
    }
    *value = get32(p + 4);
    return 0;
}


int
IOBusPCIEncodeLease(void *buffer, size_t size, uint64_t lease_id,
    uint64_t length)
{
    uint8_t *p = buffer;

    if (p == NULL || size < 24 || lease_id == 0 || length == 0) {
        errno = EINVAL;
        return -1;
    }
    memset(p, 0, 24);
    put16(p, IOBUS_PCI_PROTOCOL_VERSION);
    put16(p + 2, IOBUS_PCI_OP_LEASE_BAR);
    put64(p + 4, lease_id);
    put64(p + 12, length);
    return 24;
}

int
IOBusPCIDecodeLease(const void *buffer, size_t size, uint64_t *lease_id,
    uint64_t *length)
{
    const uint8_t *p = buffer;

    if (p == NULL || lease_id == NULL || length == NULL || size != 24 ||
        get16(p) != IOBUS_PCI_PROTOCOL_VERSION ||
        get16(p + 2) != IOBUS_PCI_OP_LEASE_BAR || get32(p + 20) != 0 ||
        get64(p + 4) == 0 || get64(p + 12) == 0) {
        errno = EPROTO;
        return -1;
    }
    *lease_id = get64(p + 4);
    *length = get64(p + 12);
    return 0;
}

int
IOBusPCIEncodeUnlease(void *buffer, size_t size)
{
    uint8_t *p = buffer;

    if (p == NULL || size < 8) {
        errno = EINVAL;
        return -1;
    }
    memset(p, 0, 8);
    put16(p, IOBUS_PCI_PROTOCOL_VERSION);
    put16(p + 2, IOBUS_PCI_OP_UNLEASE_BAR);
    return 8;
}

int
IOBusPCIDecodeUnlease(const void *buffer, size_t size)
{
    const uint8_t *p = buffer;

    if (p == NULL || size != 8 ||
        get16(p) != IOBUS_PCI_PROTOCOL_VERSION ||
        get16(p + 2) != IOBUS_PCI_OP_UNLEASE_BAR || get32(p + 4) != 0) {
        errno = EPROTO;
        return -1;
    }
    return 0;
}

int
IOBusPCIEncodeBarValue(void *buffer, size_t size, uint64_t value)
{
    uint8_t *p = buffer;

    if (p == NULL || size < 24) {
        errno = EINVAL;
        return -1;
    }
    memset(p, 0, 24);
    put16(p, IOBUS_PCI_PROTOCOL_VERSION);
    put16(p + 2, IOBUS_PCI_OP_BAR_IO);
    put64(p + 4, value);
    return 24;
}

int
IOBusPCIDecodeBarValue(const void *buffer, size_t size, uint64_t *value)
{
    const uint8_t *p = buffer;

    if (p == NULL || value == NULL || size != 24 ||
        get16(p) != IOBUS_PCI_PROTOCOL_VERSION ||
        get16(p + 2) != IOBUS_PCI_OP_BAR_IO ||
        get64(p + 12) != 0 || get32(p + 20) != 0) {
        errno = EPROTO;
        return -1;
    }
    *value = get64(p + 4);
    return 0;
}
