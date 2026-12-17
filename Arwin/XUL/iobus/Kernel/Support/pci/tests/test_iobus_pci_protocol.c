#include "IOBusPCIBrokerProtocol.h"

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>

int
main(void)
{
    uint8_t wire[IOBUS_PCI_REPLY_HEADER_SIZE +
        IOBUS_PCI_MAX_PAGE * IOBUS_PCI_DEVICE_WIRE_SIZE];
    struct iobus_pci_request request, decoded;
    struct iobus_pci_device source[2], result[2];
    size_t written, count;
    uint32_t next, generation, value;
    uint64_t lease_id, lease_length, bar_value;
    int done;

    memset(&request, 0, sizeof(request));
    request.operation = IOBUS_PCI_OP_ENUMERATE;
    request.limit = 2;
    assert(IOBusPCIEncodeRequest(wire, sizeof(wire), &request) ==
        (int)IOBUS_PCI_REQUEST_SIZE);
    assert(IOBusPCIDecodeRequest(wire, IOBUS_PCI_REQUEST_SIZE, &decoded) == 0);
    assert(decoded.operation == IOBUS_PCI_OP_ENUMERATE && decoded.limit == 2);

    wire[28] = 0;
    wire[29] = 0;
    wire[30] = 0;
    wire[31] = IOBUS_PCI_MAX_PAGE + 1;
    assert(IOBusPCIDecodeRequest(wire, IOBUS_PCI_REQUEST_SIZE, &decoded) < 0);
    assert(errno == EINVAL);

    memset(source, 0, sizeof(source));
    source[0].domain = 1;
    source[0].bus = 2;
    source[0].device = 3;
    source[0].function = 1;
    source[0].vendor = 0x8086;
    source[0].product = 0x1234;
    source[0].class_code = 2;
    source[0].unit = 4;
    memcpy(source[0].name, "iwx", 4);
    source[1].domain = 0;
    source[1].vendor = 0x10ec;
    source[1].product = 0x8852;
    memcpy(source[1].name, "rtw", 4);

    assert(IOBusPCIEncodeEnumeration(wire, sizeof(wire), source, 2,
        2, 77, 0, &written) == 0);
    assert(IOBusPCIDecodeEnumeration(wire, written, result, 2, &count,
        &next, &generation, &done) == 0);
    assert(count == 2 && next == 2 && generation == 77 && !done);
    assert(result[0].vendor == 0x8086 && result[0].product == 0x1234);
    assert(strcmp(result[0].name, "iwx") == 0);
    assert(result[1].vendor == 0x10ec && result[1].product == 0x8852);

    assert(IOBusPCIEncodeConfigValue(wire, sizeof(wire), 0xaabbccdd) == 12);
    assert(IOBusPCIDecodeConfigValue(wire, 12, &value) == 0);
    assert(value == 0xaabbccdd);
    wire[11] = 1;
    assert(IOBusPCIDecodeConfigValue(wire, 12, &value) < 0);

    memset(&request, 0, sizeof(request));
    request.operation = IOBUS_PCI_OP_READ_CONFIG;
    request.domain = 0;
    request.bus = 1;
    request.device = 2;
    request.function = 0;
    request.reg = 0x10;
    request.width = 4;
    assert(IOBusPCIEncodeRequest(wire, sizeof(wire), &request) ==
        (int)IOBUS_PCI_REQUEST_SIZE);
    request.width = 3;
    assert(IOBusPCIEncodeRequest(wire, sizeof(wire), &request) < 0);

    memset(&request, 0, sizeof(request));
    request.operation = IOBUS_PCI_OP_LEASE_BAR;
    request.domain = 1;
    request.bus = 2;
    request.device = 3;
    request.function = 1;
    request.reg = 2;
    request.flags = 1;
    assert(IOBusPCIEncodeRequest(wire, sizeof(wire), &request) ==
        (int)IOBUS_PCI_REQUEST_SIZE);
    assert(IOBusPCIDecodeRequest(wire, IOBUS_PCI_REQUEST_SIZE, &decoded) == 0);
    assert(decoded.operation == IOBUS_PCI_OP_LEASE_BAR &&
        decoded.reg == 2 && decoded.flags == 1);
    request.reg = 6;
    assert(IOBusPCIEncodeRequest(wire, sizeof(wire), &request) < 0);

    memset(&request, 0, sizeof(request));
    request.operation = IOBUS_PCI_OP_UNLEASE_BAR;
    request.lease_id = UINT64_C(0x1122334455667788);
    assert(IOBusPCIEncodeRequest(wire, sizeof(wire), &request) ==
        (int)IOBUS_PCI_REQUEST_SIZE);
    assert(IOBusPCIDecodeRequest(wire, IOBUS_PCI_REQUEST_SIZE, &decoded) == 0);
    assert(decoded.lease_id == request.lease_id);

    memset(&request, 0, sizeof(request));
    request.operation = IOBUS_PCI_OP_BAR_IO;
    request.width = 4;
    request.offset = 0x20;
    request.flags = IOBUS_PCI_BAR_READ;
    request.lease_id = 9;
    assert(IOBusPCIEncodeRequest(wire, sizeof(wire), &request) ==
        (int)IOBUS_PCI_REQUEST_SIZE);
    assert(IOBusPCIDecodeRequest(wire, IOBUS_PCI_REQUEST_SIZE, &decoded) == 0);
    assert(decoded.offset == 0x20 && decoded.width == 4);
    request.offset = 0x21;
    assert(IOBusPCIEncodeRequest(wire, sizeof(wire), &request) < 0);

    assert(IOBusPCIEncodeLease(wire, sizeof(wire), 17, 4096) == 24);
    assert(IOBusPCIDecodeLease(wire, 24, &lease_id, &lease_length) == 0);
    assert(lease_id == 17 && lease_length == 4096);
    assert(IOBusPCIEncodeUnlease(wire, sizeof(wire)) == 8);
    assert(IOBusPCIDecodeUnlease(wire, 8) == 0);
    assert(IOBusPCIEncodeBarValue(wire, sizeof(wire),
        UINT64_C(0x123456789abcdef0)) == 24);
    assert(IOBusPCIDecodeBarValue(wire, 24, &bar_value) == 0);
    assert(bar_value == UINT64_C(0x123456789abcdef0));
    return 0;
}
