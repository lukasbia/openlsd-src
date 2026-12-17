/*
 * IDS IORegistryEntry interface.
 * An entry is one named node in the IDS device/service registry.
 */
#ifndef IDS_IOREGISTRY_ENTRY_H
#define IDS_IOREGISTRY_ENTRY_H

#ifdef __cplusplus
extern "C" {
#endif

struct IDSIORegistryEntry;
typedef struct IDSIORegistryEntry IORegistryEntry;

const char *IORegistryEntryGetName(const IORegistryEntry *entry);
IORegistryEntry *IORegistryEntryGetParent(const IORegistryEntry *entry);
IORegistryEntry *IORegistryEntryGetChild(const IORegistryEntry *entry,
    unsigned int index);

#ifdef __cplusplus
}
#endif

#endif /* IDS_IOREGISTRY_ENTRY_H */
