/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 */
#include "../../IOBusPCIBrokerClient.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int
parse_number(const char *text, unsigned long maximum, unsigned long *value)
{
    char *end;
    unsigned long n;

    if (text == NULL || text[0] == '\0' || text[0] == '-') {
        errno = EINVAL;
        return -1;
    }
    errno = 0;
    n = strtoul(text, &end, 0);
    if (errno != 0 || *end != '\0' || n > maximum) {
        errno = EINVAL;
        return -1;
    }
    *value = n;
    return 0;
}

static int
list_devices(const char *socket_path)
{
    struct iobus_pci_device devices[IOBUS_PCI_MAX_PAGE];
    uint32_t offset = 0, generation = 0, next_offset, next_generation;
    size_t count, i;
    int done = 0;

    do {
        if (IOBusPCIBrokerEnumerate(socket_path, offset, generation,
            IOBUS_PCI_MAX_PAGE, devices, IOBUS_PCI_MAX_PAGE, &count,
            &next_offset, &next_generation, &done, 5000) < 0) {
            if (errno == EAGAIN && offset != 0) {
                fprintf(stderr, "PCI topology changed; restart enumeration\n");
                return 1;
            }
            perror("enumerate PCI devices");
            return 1;
        }
        for (i = 0; i < count; i++) {
            const struct iobus_pci_device *d = &devices[i];
            printf("%04" PRIx32 ":%02x:%02x.%x %04x:%04x "
                "class=%02x:%02x:%02x rev=%02x %s%u\n",
                d->domain, d->bus, d->device, d->function,
                d->vendor, d->product, d->class_code, d->subclass,
                d->programming_interface, d->revision,
                d->name[0] ? d->name : "pci", d->unit);
        }
        if (!done && next_offset <= offset) {
            fprintf(stderr, "PCI broker returned a non-advancing cursor\n");
            return 1;
        }
        offset = next_offset;
        generation = next_generation;
    } while (!done);
    return 0;
}

int
main(int argc, char **argv)
{
    unsigned long domain, bus, device, function, reg, width;
    uint32_t value;

    if (argc == 3 && strcmp(argv[2], "list") == 0)
        return list_devices(argv[1]);
    if (argc == 8 && strcmp(argv[2], "read") == 0 &&
        parse_number(argv[3], 65535, &domain) == 0 &&
        parse_number(argv[4], 255, &bus) == 0 &&
        parse_number(argv[5], 31, &device) == 0 &&
        parse_number(argv[6], 7, &function) == 0 &&
        parse_number(argv[7], 255, &reg) == 0) {
        fprintf(stderr, "read syntax requires WIDTH as the final argument\n");
        return 64;
    }
    if (argc == 9 && strcmp(argv[2], "read") == 0 &&
        parse_number(argv[3], 65535, &domain) == 0 &&
        parse_number(argv[4], 255, &bus) == 0 &&
        parse_number(argv[5], 31, &device) == 0 &&
        parse_number(argv[6], 7, &function) == 0 &&
        parse_number(argv[7], 255, &reg) == 0 &&
        parse_number(argv[8], 4, &width) == 0) {
        if (IOBusPCIBrokerReadConfig(argv[1], (uint32_t)domain,
            (uint8_t)bus, (uint8_t)device, (uint8_t)function,
            (uint16_t)reg, (uint8_t)width, &value, 5000) < 0) {
            perror("read PCI configuration register");
            return 1;
        }
        printf("0x%08" PRIx32 "\n", value);
        return 0;
    }
    fprintf(stderr,
        "usage:\n  %s SOCKET list\n"
        "  %s SOCKET read DOMAIN BUS DEVICE FUNCTION REGISTER WIDTH\n",
        argv[0], argv[0]);
    return 64;
}
