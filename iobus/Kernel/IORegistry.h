/*
 * IDS IORegistry interface.
 * The registry owns discovery, registration, lookup, and traversal of entries.
 */
#ifndef IDS_IOREGISTRY_H
#define IDS_IOREGISTRY_H

#include "IORegistryEntry.h"

#ifdef __cplusplus
extern "C" {
#endif

int IORegistryInitialize(void);
int IORegistryRegisterEntry(IORegistryEntry *entry);
IORegistryEntry *IORegistryLookupEntry(const char *name);

#ifdef __cplusplus
}
#endif

#endif /* IDS_IOREGISTRY_H */
