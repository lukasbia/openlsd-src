# I/O Bus Kernel Layer

This directory contains the initial I/O Bus interface declarations and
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

Treat these as imported platform components, not as newly authored XUL driver code.

## Required implementation work

A functional I/O Bus layer still needs concrete implementations for:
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


## PCI user-process resource boundary

The imported FreeBSD PCI character-device implementation now has an
OpenLSD per-open BAR lease interface in `sys/pciio.h` and
`Support/pci/pci_user.c`:

- `PCIOCUSERLEASE` reserves one BAR resource for the lifetime of the
  opening `/dev/pci` descriptor.
- Only PCIe functions with supported Function Level Reset (FLR) are eligible.
  The kernel resets the function before granting the BAR and again before
  returning it to NewBus. If the final reset fails, the kernel deliberately
  leaves the device/resource pinned instead of allowing a driver to inherit
  potentially stale device state.
- The lease records the owning NewBus device and resource. A NewBus busy
  reference pins the device against detach/removal, and NewBus probe/attach
  is deferred while the lease is held.
- `PCIOCUSERBARIO` permits aligned, bounds-checked 1-, 2-, 4-, and 8-byte
  reads; writes require an explicit write lease. Eight-byte I/O-port accesses
  are rejected.
- While leased, PCI bus mastering is disabled, INTx is masked, MSI is disabled,
  and MSI-X is disabled and function-masked. Raw PCI configuration writes
  require `PRIV_DRIVER`, so the service cannot re-enable DMA or MSI directly.
- `PCIOCUSERUNLEASE` releases an individual lease. Closing the descriptor
  releases all remaining leases.
- A file is limited to 32 active leases.
- Legacy raw BAR mapping and unleased BAR-I/O ioctls now fail with
  `ENOTSUP`. Raw PCI configuration writes require `PRIV_DRIVER`.

Leases are disabled by default. An administrator must explicitly set
`hw.pci.user_lease_enable=1`. The user-space wrapper is
`IOBusPCIResourceClient.h/.c`; on FreeBSD it is built as
`libiobus_pci_resource.a` by the MicroX service Makefile. Use
`iobus_pci_driver_exec` to open `/dev/pci` while privileged, pass the
descriptor to the driver as FD 3, and drop to a dedicated non-root UID/GID
before exec. Driver services use
`IOBusPCIResourceEnumerate()` and `IOBusPCIResourceReadConfig()` for
discovery/configuration reads, and acquire BAR leases through
`IOBusPCIResourceOpenFD()`. All duplicates share the inherited open-file
lease set, which the kernel releases when the driver process exits. The
driver does not need direct `/dev/pci` permissions.

This is a bounded BAR-register access primitive, not yet a complete isolated
driver environment. It does not provide DMA buffers or IOMMU domain
assignment, user-space interrupt/MSI/MSI-X delivery, firmware lifecycle,
power management, or high-throughput data paths. FLR is used to reset
supported devices at lease boundaries, but this is not a general firmware or
device recovery framework. Do not migrate Wi-Fi drivers or other
DMA/interrupt-dependent drivers to user space yet.
