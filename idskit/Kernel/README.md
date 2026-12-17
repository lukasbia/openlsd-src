# IDS Kernel

This directory contains IDS's kernel-side I/O architecture and the supporting
hardware-platform code imported from FreeBSD.

## IDS I/O interfaces

The following headers establish the initial IDS-facing contracts. They are
interface scaffolding, not complete or Apple-compatible implementations.

- `IORegistryEntry.h` — declares a registry node: its name and its parent/child
  relationships. Device and service objects will be represented by entries.
- `IORegistry.h` — declares the system-wide registry operations for
  initialization, registering entries, and looking entries up by name.
- `IOUserClient.h` — declares the kernel-side connection to a user process.
  It defines method-dispatch arguments and open/close/dispatch entry points.
  The implementation must enforce access control and validate all buffers.
- `IOConnectCallMethod.h` — declares the user-space call contract for invoking
  a selector on an established user-client connection. It is an ABI/API
  declaration; the actual user-space library and kernel transport are not
  implemented here.

## Existing registry foundation

- `subr_bus.c` is the imported FreeBSD NewBus device-registry implementation.
  It supplies device objects, parent/child relationships, registration,
  enumeration, classes, properties, and lookup facilities. IDS can adapt this
  as a foundation, but it is not Apple's IORegistry implementation.

## Hardware and bus support

- `Support/acpica/` contains imported ACPI subsystem and platform-device code.
- `Support/pci/` contains imported PCI bus/controller support.
- `Support/usb/` contains imported USB controller and USB device support.

These are existing FreeBSD-derived sources retained as kernel/platform support.
They are not new IDS-native implementations.

## Implementation status

The four headers define initial interface boundaries only. The registry data
structures, property model, synchronization, user-client lifecycle, syscall
or IPC transport, authorization checks, and method dispatch implementation
remain to be implemented and integrated with XUL's kernel.
