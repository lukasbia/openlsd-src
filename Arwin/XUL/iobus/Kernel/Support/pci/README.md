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
- Reject all other operation IDs. There is no configuration write operation.

The broker opens `/dev/pci` while privileged, verifies it is a character
device, then resets supplementary groups and drops to the configured
non-root UID/GID before accepting IPC. FreeBSD's PCI character-device open
path may reject writable opens at elevated securelevel; start this broker
before raising securelevel or use a future kernel-native broker interface.
The open descriptor remains private to the broker. Its only RPC handlers are
enumeration and bounded configuration reads. The socket directory must be owned by the service UID/GID, owner
writable, and not group/world writable. MicroX also enforces same-effective-UID
peer authentication.

Use one dedicated `iobus` account for this broker and the driver-service
processes that need to query PCI. The current MicroX transport authenticates
only by effective UID, so every process sharing that UID can invoke the same
read-only broker API. Do not run unrelated services under that identity.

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
The protocol codec has portable unit tests and does not require FreeBSD
headers.

## Kernel-side BAR guard

The imported `pci_user.c` now rejects `PCIOCBARMMAP` and `PCIOCBARIO`
requests when the target PCI function has an attached kernel driver. The
attached-state check and each BAR operation run under the PCI topology lock,
preventing a NewBus attach/detach transition from racing an individual raw BAR
operation. This protects bound kernel drivers from the legacy `/dev/pci`
resource path.

This is not a persistent lease. An unattached device can still be accessed by
a process that has permission to open `/dev/pci` read/write, and the MicroX
broker does not currently forward BAR operations. Keep `/dev/pci` restricted
to root.

## Not yet implemented

This remains a PCI discovery/configuration boundary, not a complete user-space
driver framework. It does not grant per-open BAR leases, map BAR resources
through a revocable handle, allocate DMA-safe memory, establish IOMMU domains,
route interrupts/MSI/MSI-X, quiesce or detach a kernel driver, or provide
hot-unplug lifetime handles. Wi-Fi drivers cannot yet be moved out of the
kernel on the strength of this broker alone.
