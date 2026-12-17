# IOBus PCI configuration broker

The first user-process PCI boundary is implemented by
`iobus_pci_broker.c`. It is a FreeBSD-specific user-space service built on
the imported `/dev/pci` ioctl interface and MicroX's AF_UNIX RPC transport.

## Implemented operations

- Enumerate PCI functions through `PCIOCGETCONF`, with bounded pages and
  topology-generation cursors.
- Read 8-, 16-, and 32-bit PCI configuration registers through
  `PCIOCREAD`, with BDF, alignment, and 256-byte configuration-space bounds
  checked before dispatch.
- Serialize the broker ABI in network byte order. It does not expose native
  FreeBSD `struct pci_conf` or `struct pci_io` layouts over IPC.
- Acquire and release per-open BAR leases through kernel ioctls.
- Perform bounded BAR register reads and explicit write-lease register writes.
- Reject raw PCI configuration writes, raw BAR mappings, DMA, and interrupt
  operations.

The broker opens `/dev/pci` while privileged, verifies it is a character
device, then resets supplementary groups and drops to the configured
non-root UID/GID before accepting IPC. The kernel permits writable opens for
the constrained lease ABI at elevated securelevel; raw PCI configuration
writes retain both securelevel and `PRIV_DRIVER` checks. The open descriptor
remains private to the broker. Each broker instance should run under the
same dedicated UID as exactly one driver service, with a distinct socket path.
MicroX accepts only same-effective-UID peers, so separate broker instances
provide a coarse per-driver boundary. Do not reuse one UID for unrelated
drivers. The socket directory must be owned by the service UID/GID, owner
writable, and not group/world writable. MicroX also enforces same-effective-UID
peer authentication.

Use a distinct non-root UID/GID for each driver and its matching broker
instance. The broker opens `/dev/pci` while privileged, then drops to that
driver identity. The driver's IPC client can access only the broker socket
owned by that identity. Every process sharing that UID can invoke the same
broker API, so do not reuse the identity for unrelated services.

## Build and run

On FreeBSD, `make iobus_pci_broker` builds the privileged broker and
`make iobus_pci_client` builds the diagnostic client. Create a private
directory such as `/var/run/iobus`, owned by the configured service UID/GID
and mode 0750. The supervisor must start the broker as root so it can open
`/dev/pci`; pass the non-root identity as the broker's final two arguments.
The service itself drops privileges before binding its socket. If the broker
crashes, its next supervised start probes the old socket, confirms that it is
not accepting connections, and removes only the same owned socket inode.

Example supervisor record (replace IDs and paths for the target system):

```text
iobus-pci 1337 /var/run/iobus/pci.sock - - /usr/local/sbin/iobus_pci_broker /var/run/iobus/pci.sock 1337 1002 1002
```

The matching client command is:

```sh
iobus_pci_client /var/run/iobus/pci.sock list
iobus_pci_client /var/run/iobus/pci.sock read 0 0 0 0 0 4
```

The library API in `IOBusPCIBrokerClient.h` is intended for driver services.
It supports enumeration, config reads, BAR lease acquisition/release, and
bounded BAR register access. The protocol codec has portable unit tests and
does not require FreeBSD headers.

## Kernel-side BAR leases

The imported FreeBSD `pci_user.c` now implements per-open BAR resource
leases using NewBus resource allocation:

- `PCIOCUSERLEASE` reserves an unclaimed BAR exclusively on the calling
  `/dev/pci` descriptor. It refuses devices with an attached kernel driver.
- The lease holds a NewBus busy reference, so `device_detach()` and device
  deletion are rejected while a process owns the resource.
- `PCIOCUSERBARIO` provides aligned, bounds-checked 1-, 2-, 4-, and 8-byte
  register accesses. Writes require a lease created with
  `PCI_USER_LEASE_WRITE`; 8-byte I/O-port accesses are rejected.
- During a lease, bus mastering is disabled, INTx is masked, MSI is disabled,
  and MSI-X is disabled and function-masked. The service cannot re-enable
  these through PCI config writes because those require `PRIV_DRIVER`.
- `PCIOCUSERUNLEASE` releases one lease. Closing the descriptor releases all
  remaining leases. A descriptor may own at most 32 leases.
- Raw BAR mapping (`PCIOCBARMMAP`) and unleased BAR I/O (`PCIOCBARIO`) are
  disabled. Raw PCI configuration writes require `PRIV_DRIVER`.

Leases are disabled by default. An administrator must explicitly set
`hw.pci.user_lease_enable=1` after reviewing which services can open `/dev/pci`.
The direct user-space API `IOBusPCIResourceClient.h/.c` is available for
privileged diagnostics. For isolated drivers, use the broker API in
`IOBusPCIBrokerClient.h`: the driver never opens `/dev/pci` and cannot access
another broker instance's per-open leases. The protocol codec tests exercise
lease, unlease, and BAR-I/O framing.

Grant `/dev/pci` access only to the specific driver-service identity through
devfs permissions. Use a distinct UID per driver service. Writable raw PCI
configuration operations remain restricted by `PRIV_DRIVER`; the lease API
does not expose those operations.

## Remaining isolation requirements

This implementation only reserves and accesses BAR registers. It does not
provide DMA-safe allocations, IOMMU domain setup, interrupt/MSI/MSI-X
registration or delivery, device reset and firmware lifecycle, power
management, or high-throughput memory mapping. It is therefore not sufficient
to run Intel, Realtek, or other Wi-Fi drivers in user space. Keep those drivers
in the kernel until DMA and interrupt isolation have real implementations and
hardware/virtual-device tests.
