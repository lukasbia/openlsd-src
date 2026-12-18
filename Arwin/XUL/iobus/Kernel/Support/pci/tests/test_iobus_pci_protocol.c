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
    int done;

    memset(&request, 0, sizeof(request));
    request.operation = IOBUS_PCI_OP_ENUMERATE;
    request.limit = 2;
    assert(IOBusPCIEncodeRequest(wire, sizeof(wire), &request) ==
        (int)IOBUS_PCI_REQUEST_SIZE);
    assert(IOBusPCIDecodeRequest(wire, IOBUS_PCI_REQUEST_SIZE, &decoded) == 0);
    assert(decoded.operation == IOBUS_PCI_OP_ENUMERATE && decoded.limit == 2);

    wire[24] = 0;
    wire[25] = 0;
    wire[26] = 0;
    wire[27] = IOBUS_PCI_MAX_PAGE + 1;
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
    source[0].name[4] = 'X';
    source[1].domain = 0;
    source[1].vendor = 0x10ec;
    source[1].product = 0x8852;
    memcpy(source[1].name, "rtw", 4);

    assert(IOBusPCIEncodeEnumeration(wire, sizeof(wire), source, 2,
        2, 77, 0, &written) == 0);
    source[1].device = 32;
    assert(IOBusPCIEncodeEnumeration(wire, sizeof(wire), source, 2,
        2, 77, 0, &written) < 0 && errno == EINVAL);
    source[1].device = 0;
    memset(result, 0xa5, sizeof(result));
    wire[IOBUS_PCI_REPLY_HEADER_SIZE + IOBUS_PCI_DEVICE_WIRE_SIZE + 5] = 32;
    assert(IOBusPCIDecodeEnumeration(wire, written, result, 2, &count,
        &next, &generation, &done) < 0 && errno == EPROTO);
    assert(result[0].vendor == 0xa5a5 && result[1].vendor == 0xa5a5);
    wire[IOBUS_PCI_REPLY_HEADER_SIZE + IOBUS_PCI_DEVICE_WIRE_SIZE + 5] = 0;
    assert(IOBusPCIDecodeEnumeration(wire, written, result, 2, &count,
        &next, &generation, &done) == 0);
    assert(count == 2 && next == 2 && generation == 77 && !done);
    assert(result[0].vendor == 0x8086 && result[0].product == 0x1234);
    assert(strcmp(result[0].name, "iwx") == 0);
    assert(result[0].name[4] == '\0');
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

    return 0;
}
