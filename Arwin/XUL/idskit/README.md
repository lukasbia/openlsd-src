# IDS Kit

IDS Kit is XUL's device and driver infrastructure, organized under `idskit/`.

## Directory layout

- `Kernel/`: IDS I/O architecture, registry and user-client interface
  declarations, the imported NewBus registry foundation, and supporting
  ACPI/PCI/USB platform code under `Kernel/Support/`.
- `drivers/`: destination for XUL/IDS hardware-specific drivers such as
  Wi-Fi, Ethernet, Bluetooth, graphics, audio, storage, and input devices.
- `kern/`: supporting FreeBSD kernel facilities such as interrupts, locks,
  mutexes, bus DMA, kobj, resource management, sleep queues, and task queues.
- `sys/`: supporting kernel headers and interfaces for buses, DMA, interrupts,
  kobj, locking, resource management, and task queues.
- `libkern/`: architecture-specific and general kernel support routines.
- `libsa/`: standalone support library sources.

## IDS I/O interfaces

See `Kernel/README.md` for the initial interface declarations and status of
IORegistry, IORegistryEntry, IOUserClient, and IOConnectCallMethod. These are
IDS design scaffolding, not complete or Apple-compatible I/O Kit APIs.

## Source and integration status

The imported files are FreeBSD-derived components. Their dependencies, build
rules, and architecture-specific integration still need to be reconciled with
XUL; this import does not claim that IDS Kit currently builds as a standalone
subsystem. Preserve applicable upstream license and attribution notices.
