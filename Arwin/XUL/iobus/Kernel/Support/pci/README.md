# IOBus PCI discovery and user-process resource boundary

The FreeBSD-specific `iobus_pci_broker.c` service exposes PCI discovery and
configuration reads over MicroX IPC. BAR resource leases are deliberately
not brokered: they are tied to a descriptor inherited by the driver process
so a crash closes the descriptor and triggers kernel cleanup.

## Discovery broker

Implemented operations:

- Enumerate PCI functions through `PCIOCGETCONF`, with bounded pages and
  topology-generation cursors.
- Read 8-, 16-, and 32-bit PCI configuration registers through `PCIOCREAD`,
  with BDF, alignment, and 256-byte configuration-space bounds checked before
  dispatch.
- Serialize the broker ABI in network byte order; native FreeBSD
  `struct pci_conf` and `struct pci_io` layouts never cross IPC.
- No raw PCI configuration writes, BAR mappings, DMA, interrupt, or lease
  operation is exposed by this discovery broker.

The broker opens `/dev/pci` while privileged, verifies it is a character
device, resets supplementary groups, and drops to its configured non-root
UID/GID before accepting IPC. Raw PCI configuration writes retain securelevel
and `PRIV_DRIVER` checks. Use a private socket directory owned by the broker
identity and not group/world writable.

Run one discovery broker per driver identity if a driver needs the IPC
discovery API. MicroX authenticates peers by effective UID, so the matching
driver service and broker share a dedicated non-root UID/GID. Do not reuse
that identity for unrelated services.

On FreeBSD, `make iobus_pci_broker` builds the broker and
`make iobus_pci_client` builds the diagnostic client. The protocol codec has
portable unit tests and does not require FreeBSD headers. The FreeBSD
userland test target also checks that the resource client rejects invalid BAR
ranges, alignment, widths, and write values before issuing device ioctls.

## Kernel-side BAR leases

The imported FreeBSD `pci_user.c` implements per-open BAR resource leases
through the following OpenLSD ioctls:

- `PCIOCUSERLEASE` reserves an unclaimed BAR exclusively on the calling
  `/dev/pci` open file. It refuses devices with an attached kernel driver.
- The privileged launcher first uses `PCIOCUSERBIND` to bind that open file
  to one BDF, one non-root service UID, and an explicit BAR bitmask. The
  binding cannot be changed after setup; every delegated ioctl is restricted to
  that UID, which can lease only the selected function and BARs in the mask. The binding holds a NewBus
  busy reference for the descriptor lifetime, preventing attach/detach while
  reserved. Binding also quiesces and FLR-resets the function before the
  descriptor can be delegated; if this fails, delegation is refused and the
  device is pinned in quarantine. A PCI function cannot be bound or actively
  leased by another open file at the same time. Unbound direct leases remain
  restricted to callers with `PRIV_DRIVER`.
- Only PCIe functions with supported Function Level Reset (FLR) are eligible.
  The kernel quiesces and resets the function during descriptor binding,
  before the service starts. It resets again when the final BAR lease is
  released; intermediate BAR leases do not reset a function that is still
  owned by the same service.
- The binding and each active BAR lease hold NewBus busy references, which
  prevent probe, attach, detach, and deletion while reserved.
- `PCIOCUSERBARIO` performs aligned, bounds-checked 1-, 2-, 4-, and 8-byte
  register accesses. Writes require an explicit write lease; 8-byte I/O-port
  accesses are rejected.
- From descriptor binding through final lease release, bus mastering is
  disabled, INTx is masked, MSI is disabled, and MSI-X is disabled and
  function-masked. Raw PCI configuration writes require `PRIV_DRIVER` and
  are rejected for any function that is bound, leased, or quarantined, so a
  separate privileged `/dev/pci` descriptor cannot bypass the reservation.
- User-space DMA allocation/mapping and MSI/MSI-X interrupt delivery are
  not implemented yet. The delegated function remains unable to initiate DMA;
  current services can perform only bounded BAR register I/O. The kernel's
  IOMMU/busdma infrastructure is present, but it is not yet exposed through
  the user-space PCI lease ABI.
- A policy-bound descriptor may enumerate, read PCI configuration space, and
  acquire BAR leases only for its assigned BDF and allowed BAR mask. The launcher also restricts the descriptor's ioctl allowlist,
  excluding `PCIOCWRITE`, `PCIOCBARMMAP`, and unleased `PCIOCBARIO`.
- `PCIOCUSERUNLEASE` revokes register access before attempting reset and
  resource release. If that operation fails, the lease remains attached to
  the open descriptor in a non-accessible "releasing" state, and the owner may
  retry the unlease ioctl. Closing the final descriptor reference makes one
  final cleanup attempt. A file is limited to 32 leases.
- If reset, quiescing, or rollback fails during lease setup, or the final
  descriptor cleanup cannot safely release a lease, the kernel keeps the
  device busy and retains quarantine records. Outstanding BAR leases for that
  function are invalidated and quarantined together; allocated resource
  handles are retained rather than returned to NewBus while hardware state
  is uncertain. Further lease attempts for that same PCI function are
  rejected while the quarantine record exists.
- The read-only `hw.pci.user_lease_quarantine_count` sysctl reports how many
  quarantine records remain pinned after such failures. Records include
  retained BAR leases and devices whose reset failed during descriptor
  binding. A nonzero value requires operator investigation; this
  implementation does not yet provide an online recovery operation.
- Raw BAR mapping (`PCIOCBARMMAP`) and unleased BAR I/O (`PCIOCBARIO`) are
  disabled.

Leases are disabled by default. An administrator must explicitly set
`hw.pci.user_lease_enable=1` before binding or leasing a device. Setting it
back to zero blocks new bindings, leases, and BAR I/O while still permitting
lease release and close-time cleanup.

## Crash-safe driver descriptor handoff

Use `iobus_pci_driver_exec` to launch each driver service. The supervisor
starts this small launcher as root. Its arguments include decimal target UID/GID, decimal PCI
domain/bus/device/function, a decimal BAR mask (bit N permits BAR N), and
the absolute driver executable path. It
opens `/dev/pci`, verifies the device node, binds the open file to that BDF,
UID, and BAR mask with `PCIOCUSERBIND`, places the descriptor at FD 3, clears
close-on-exec, then restricts the ioctl allowlist to `PCIOCGETCONF`,
`PCIOCREAD`, `PCIOCUSERLEASE`, `PCIOCUSERUNLEASE`, and `PCIOCUSERBARIO`.
It closes unrelated descriptors, clears the inherited environment and
supplementary groups, drops GID/UID, and execs the driver. The service receives
`IOBUS_PCI_FD=3` and the assigned BDF/BAR mask in `IOBUS_PCI_DOMAIN`,
`IOBUS_PCI_BUS`, `IOBUS_PCI_DEVICE`, `IOBUS_PCI_FUNCTION`, and
`IOBUS_PCI_BAR_MASK`. The privileged binding ioctl is not delegated.

The user-space library `IOBusPCIResourceClient.h/.c` provides
`IOBusPCIResourceInit()` and `IOBUS_PCI_RESOURCE_INITIALIZER` for initializing
resource handles before their first open, plus `IOBusPCIResourceEnumerate()`, `IOBusPCIResourceReadConfig()`, and
`IOBusPCIResourceOpenFD()`. Callers must initialize each handle before its
first open; opening an already-active handle returns `EBUSY` without replacing
or leaking its descriptor or lease. The client duplicates the inherited descriptor and
acquires a kernel BAR lease. The duplicate shares the same per-open kernel
lease set. BAR read/write helpers reject unaligned or out-of-range accesses
before issuing an ioctl; writes also reject values that do not fit the
requested width. The kernel repeats all bounds, alignment, lease, and
permission checks and remains the security boundary. Explicit close releases
the lease; if the driver crashes, the inherited descriptor and all duplicates
close, causing the kernel's cdev private-data destructor to reset and release
every remaining lease.

Build `iobus_pci_driver_exec` and `libiobus_pci_resource.a` with the
FreeBSD MicroX service Makefile. Do not grant the driver direct `/dev/pci`
permissions; only the root launcher opens it before dropping credentials.

## Remaining isolation requirements

This is a bounded BAR-register access primitive, not a complete isolated
hardware-driver framework. It does not provide DMA buffers or IOMMU domain
assignment, user-space interrupt/MSI/MSI-X delivery, firmware lifecycle,
power management, or high-throughput memory mapping. Wi-Fi and other
DMA/interrupt-dependent drivers must remain in the kernel until those
facilities have real implementations and hardware/virtual-device tests.
