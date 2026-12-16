# IDS Kit

IDS Kit is XUL's device and driver infrastructure. It reuses selected FreeBSD kernel
components as a low-level foundation; it is not a drop-in implementation of Apple's
I/O Kit APIs.

## Imported components

- `kern/`: FreeBSD Newbus core plus interrupt handling, kernel locks, mutexes,
  bus DMA, kobj, resource management, sleep queues, and task queues.
- `sys/`: Newbus headers plus bus DMA, interrupt, kobj, locking, resource-manager,
  and task-queue interfaces.
- `dev/pci/`: FreeBSD PCI bus and host-bridge implementation.
- `dev/usb/`: FreeBSD USB core and class/controller support.
- `dev/acpica/`: FreeBSD ACPI device and platform integration.
- `libkern/`: architecture-specific FreeBSD kernel support sources.
- `libsa/`: FreeBSD standalone support library sources.

## XNU I/O Kit concepts still requiring IDS implementations

FreeBSD does not provide direct equivalents for the complete XNU object and service
model. IDS still needs its own higher-level service lifecycle, registry/property model,
driver catalogue and matching policy, work-loop/command-gate abstractions, memory
descriptor API, power-management policy, and user-client interface.

There is no direct FreeBSD `pexpert` subtree. Platform-expert behavior must be built
from the relevant FreeBSD architecture, ACPI, firmware, and bus facilities rather
than importing a nonexistent directory.

## Source and integration status

The imported files are sourced from the FreeBSD tree already present under `XUL/`.
They are staged here as IDS Kit components. Their dependencies, build rules, and
architecture-specific integration still need to be reconciled with XUL; this import
does not claim that IDS Kit currently builds as a standalone subsystem.
