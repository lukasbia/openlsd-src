/*-
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 OpenLSD contributors.
 */
#if !defined(__FreeBSD__)
#error "resource client tests require the FreeBSD PCI lease interface"
#endif

#include "../../../IOBusPCIResourceClient.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

static int
expect_error(const char *name, int result, int expected)
{
    if (result == -1 && errno == expected)
        return 0;
    fprintf(stderr, "%s: result=%d errno=%d expected=%d\n",
        name, result, errno, expected);
    return -1;
}

int
main(void)
{
    struct IOBusPCIResource resource;
    struct IOBusPCIResource unopened;
    uint64_t value = 0;
    int failures = 0;

    IOBusPCIResourceInit(&resource);
    resource.fd = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (resource.fd < 0) {
        perror("open /dev/null");
        return 1;
    }
    resource.lease_id = 1;
    resource.length = 16;

    IOBusPCIResourceInit(&unopened);
    failures += expect_error("failed open preserves initialized handle",
        IOBusPCIResourceOpenFD(&unopened, resource.fd, 0, 0, 0, 0, 0,
            0, IOBUS_PCI_RESOURCE_READ_ONLY, &value), ENOTTY) != 0;
    if (unopened.fd != -1 || unopened.lease_id != 0 ||
        unopened.length != 0) {
        fprintf(stderr, "failed open corrupted the initialized handle\\n");
        failures++;
    }

    failures += expect_error("open refuses an active resource handle",
        IOBusPCIResourceOpenFD(&resource, resource.fd, 0, 0, 0, 0, 0,
            0, IOBUS_PCI_RESOURCE_READ_ONLY, &value), EBUSY) != 0;
    if (fcntl(resource.fd, F_GETFD) < 0) {
        perror("active resource descriptor was lost");
        failures++;
    }

    failures += expect_error("out-of-range read",
        IOBusPCIResourceRead(&resource, 14, 4, &value), EINVAL) != 0;
    failures += expect_error("unaligned read",
        IOBusPCIResourceRead(&resource, 2, 4, &value), EINVAL) != 0;
    failures += expect_error("invalid read width",
        IOBusPCIResourceRead(&resource, 0, 3, &value), EINVAL) != 0;
    failures += expect_error("out-of-range write",
        IOBusPCIResourceWrite(&resource, 15, 2, 1), EINVAL) != 0;
    failures += expect_error("write value overflow",
        IOBusPCIResourceWrite(&resource, 0, 1, 0x100), ERANGE) != 0;

    /* Valid arguments reach the ioctl; /dev/null rejects the PCI command. */
    failures += expect_error("valid read reaches ioctl",
        IOBusPCIResourceRead(&resource, 0, 4, &value), ENOTTY) != 0;
    failures += expect_error("valid write reaches ioctl",
        IOBusPCIResourceWrite(&resource, 0, 4, 1), ENOTTY) != 0;

    if (close(resource.fd) < 0) {
        perror("close /dev/null");
        failures++;
    }
    return failures == 0 ? 0 : 1;
}
