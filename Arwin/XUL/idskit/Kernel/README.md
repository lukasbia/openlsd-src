# IDS Kernel I/O Layer

This directory contains the initial IDS-facing I/O interface declarations and
the imported FreeBSD-derived bus/platform support used as a possible
implementation foundation.

## Interface declarations

| Header | Intended responsibility | Current status |
| --- | --- | --- |
| `IORegistryEntry.h` | Registry node identity and parent/child relationships | Declaration/scaffolding |
| `IORegistry.h` | Registry initialization, registration, and lookup | Declaration/scaffolding |
| `IOUserClient.h` | Kernel-side client lifecycle and selector dispatch contract | Declaration/scaffolding |
| `IOConnectCallMethod.h` | User-space method-call API contract | Declaration/scaffolding only; no transport implementation |

These headers do not constitute a complete I/O Kit implementation and do not
promise Apple ABI/API compatibility. In particular, declaring a user-client
call interface does not implement a syscall, IPC transport, or kernel dispatch
path.

## Existing FreeBSD-derived foundation

- `subr_bus.c` is based on FreeBSD NewBus device infrastructure. It provides
  useful device/bus concepts but is not Apple's IORegistry.
- `Support/acpica/` contains ACPI subsystem and platform-device support.
- `Support/pci/` contains PCI bus/controller support.
- `Support/usb/` contains USB controller and device support.

Treat these as imported platform components, not as newly authored IDS code.

## Required implementation work

A functional IDS I/O layer still needs concrete implementations for:
- registry storage, object lifetime, ownership, property representation, and
  thread-safe lookup;
- device matching and deterministic probe/attach/detach lifecycle;
- resource management and rollback for failed attachment;
- user-client authorization, selector validation, buffer bounds checking,
  transport, cancellation, and teardown;
- integration with XUL's kernel build, memory allocator, locks, and driver model;
- tests for concurrency, malformed requests, partial initialization, and teardown.

Do not expose an interface to user space until its security and lifetime rules
are implemented and tested.

## Licensing

Retain all applicable FreeBSD and third-party notices in imported files.
Review the parent [COPYRIGHT](../../COPYRIGHT) file and local component
licenses before redistribution.
