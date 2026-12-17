# IDS Kernel

This directory contains IDS's kernel-side device infrastructure and the planned
kernel interfaces that provide the core of XUL's I/O and driver model.

## Registry foundation

- `subr_bus.c` is the imported FreeBSD NewBus device-registry implementation.
  It provides device objects, parent/child relationships, device registration
  and enumeration, classes, properties, and lookup facilities. IDS can build
  its registry and service model on this foundation, but this file is not an
  implementation of Apple's IORegistry APIs.

## XNU I/O Kit concepts for IDS

The following names describe interfaces and responsibilities that IDS must
implement or adapt. They are architectural targets, not claims that the
corresponding Apple classes or functions already exist in this source tree.

### IORegistry

The system-wide device and service registry. It is the access point for
discovering registered objects, traversing the device/service hierarchy, and
finding objects by name or matching properties. In IDS, this role belongs to
the registry service built on the kernel's device tree.

### IORegistryEntry

The base registry object representing one node in the registry. An entry has
a name, properties, and relationships to parent and child entries. Concrete
device and service objects are represented as registry entries so that they
can be discovered and matched consistently.

### IOUserClient

The kernel-side connection object used to expose a controlled interface from
a kernel service or driver to a user-space client. It is responsible for
creating and managing client connections, validating requests, enforcing
permissions, and dispatching supported operations. IDS needs its own security
and lifetime rules for this interface.

### IOConnectCallMethod

A user-space I/O Kit call used to invoke a method on an established user-client
connection. The caller supplies a method selector and input/output data.
The kernel-side user client validates the request and dispatches the selected
operation. IDS should provide an equivalent call path through its own
user-client ABI; this is a call interface, not a registry object or driver.

## Intended separation

- Registry objects and lookup belong to the kernel registry implementation.
- User-client connections and method dispatch provide the controlled
  user-space-to-kernel boundary.
- Hardware-specific device support belongs in the sibling `drivers/`
  directory, not in this directory.
- Bus, interrupt, DMA, locking, and kernel utility code remain supporting
  infrastructure and should only be moved here when they are part of IDS's
  own kernel implementation.

## Implementation status

The imported `subr_bus.c` is a FreeBSD-derived foundation. The IDS-specific
IORegistryEntry model, IORegistry service, IOUserClient lifecycle, and
IOConnectCallMethod-compatible ABI still need to be designed and implemented.
