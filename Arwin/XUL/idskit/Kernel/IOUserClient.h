/*
 * IDS IOUserClient interface.
 * A user client represents a permission-checked connection from a user process
 * to a kernel service. Implementations must validate ownership, selectors,
 * buffer sizes, and object lifetime before dispatching a request.
 */
#ifndef IDS_IOUSERCLIENT_H
#define IDS_IOUSERCLIENT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct IDSIOUserClient;
typedef struct IDSIOUserClient IOUserClient;
typedef int (*IOUserClientMethod)(IOUserClient *client,
    const uint64_t *scalarInput, uint32_t scalarInputCount,
    const void *structureInput, size_t structureInputSize,
    uint64_t *scalarOutput, uint32_t *scalarOutputCount,
    void *structureOutput, size_t *structureOutputSize);

int IOUserClientOpen(IOUserClient *client, unsigned int clientID);
int IOUserClientClose(IOUserClient *client, unsigned int clientID);
int IOUserClientDispatch(IOUserClient *client, uint32_t selector,
    const uint64_t *scalarInput, uint32_t scalarInputCount,
    const void *structureInput, size_t structureInputSize,
    uint64_t *scalarOutput, uint32_t *scalarOutputCount,
    void *structureOutput, size_t *structureOutputSize);

#ifdef __cplusplus
}
#endif

#endif /* IDS_IOUSERCLIENT_H */
