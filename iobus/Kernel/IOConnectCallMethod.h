/*
 * IDS IOConnectCallMethod ABI declaration.
 * This is the user-space entry point for invoking a selector on an established
 * IOUserClient connection. The kernel-side IOUserClient validates and
 * dispatches the request. This header defines the contract only; it does not
 * implement a syscall, Mach transport, or kernel dispatcher.
 */
#ifndef IDS_IOCONNECT_CALL_METHOD_H
#define IDS_IOCONNECT_CALL_METHOD_H

#include <stddef.h>
#include <stdint.h>

typedef uint32_t io_connect_t;
typedef int32_t kern_return_t;

#ifdef __cplusplus
extern "C" {
#endif

kern_return_t IOConnectCallMethod(io_connect_t connection, uint32_t selector,
    const uint64_t *scalarInput, uint32_t scalarInputCount,
    const void *structureInput, size_t structureInputSize,
    uint64_t *scalarOutput, uint32_t *scalarOutputCount,
    void *structureOutput, size_t *structureOutputSize);

#ifdef __cplusplus
}
#endif

#endif /* IDS_IOCONNECT_CALL_METHOD_H */
