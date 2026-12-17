# IDS Kit

IDS Kit is XUL's device and driver infrastructure. Its source is organized
under `idskit/`.

## Directory layout

- `Kernel/`: kernel-side IDS device registry and user-client architecture.
  The imported `subr_bus.c` file is the FreeBSD NewBus registry foundation;
  IDS-specific IORegistry and user-client interfaces remain to be implemented.
- `drivers/`: hardware support modules, including future Wi-Fi, Ethernet,
  Bluetooth, graphics, storage, audio, and input drivers. Existing `acpica/`,
  `pci/`, and `usb/` trees provide imported platform and bus support.
- `kern/`: supporting FreeBSD kernel facilities such as interrupts, locks,
  mutexes, bus DMA, kobj, resource management, sleep queues, and task queues.
- `sys/`: supporting kernel headers and interfaces for buses, DMA, interrupts,
  kobj, locking, resource management, and task queues.
- `libkern/`: architecture-specific and general kernel support routines.
- `libsa/`: standalone support library sources.

## XNU I/O Kit concepts

IDS is intended to provide its own equivalents for the relevant I/O Kit
responsibilities; it is not a drop-in implementation of Apple's I/O Kit APIs.

- **IORegistry**: system-wide registry for discovering and traversing devices
  and services.
- **IORegistryEntry**: base object for a registry node, including its name,
  properties, and parent/child relationships.
- **IOUserClient**: kernel-side connection object that exposes controlled
  service operations to user space.
- **IOConnectCallMethod**: user-space call path that invokes a selected method
  on an established user-client connection.

See `Kernel/README.md` for the responsibilities and implementation status of
these interfaces.

## Source and integration status

The imported files are sourced from the FreeBSD tree already present under
`XUL/`. They are staged here as IDS Kit components. Their dependencies,
build rules, and architecture-specific integration still need to be reconciled
with XUL; this import does not claim that IDS Kit currently builds as a
standalone subsystem.

There is no direct FreeBSD `pexpert` subtree. Platform-expert behavior must
be built from the relevant architecture, ACPI, firmware, and bus facilities
rather than importing a nonexistent directory.
