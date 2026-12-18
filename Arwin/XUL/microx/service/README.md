# microx user-space service IPC

This directory contains the user-process IPC/RPC runtime for microx. Each
service runs in its own OS process and communicates over a local
AF_UNIX SOCK_SEQPACKET endpoint. The supervisor monitors child processes and
restarts failed services.

## Build

On a FreeBSD XUL build, `libexec/microx` builds and installs
`/usr/sbin/microx_supervisord`. The portable makefile here also supports
building the library, runner, echo example, and tests:

- `make` builds `libmicrox_service.a` and `microx_supervisord`.
- `make example_echo_service` builds the sample service.
- `make iobus_pci_client` builds the portable PCI broker client.
- On FreeBSD, `make iobus_pci_broker` builds the privileged PCI configuration service.
- On FreeBSD, `make libiobus_pci_resource.a` builds the PCI BAR lease client library.
- On FreeBSD, `make iobus_pci_driver_exec` builds the privileged descriptor-handoff launcher.
- `make test` builds and runs transport, restart-limit, configuration,
fault-injection, mutual peer-UID rejection, and IOBus PCI protocol tests. The fault-injection test kills
one service process and checks that its peer and supervisor remain responsive
while the failed service is restarted and the surviving worker process is
terminated.
- `make clean` removes generated artifacts.


## PCI BAR resource leases

The FreeBSD kernel provides per-open BAR leases. Only PCIe functions with
supported Function Level Reset (FLR) can be delegated. The privileged bind
operation quiesces and resets a function before handing its descriptor to an
unprivileged service; final BAR-lease release resets it again. The kernel
disables bus mastering, masks
INTx/MSI/MSI-X, verifies those controls by reading PCI configuration space
back, and pins the NewBus device for the bound descriptor and each active lease. A failed
configuration read-back or reset aborts the handoff. If reset or resource
release fails, all outstanding BAR leases for that function are invalidated
and their resources and device busy references are retained on a kernel
quarantine list rather than returning potentially stale state to a kernel
driver. A failed reset during descriptor binding also leaves the device
pinned in quarantine and prevents the service from starting. The quarantine
is intentionally fail-closed and currently requires reboot for recovery.

Enable leases explicitly as administrator with
`sysctl hw.pci.user_lease_enable=1`. They are disabled by default. Setting
the sysctl back to `0` blocks new bindings, leases, and BAR I/O while leaving
unlease and close-time cleanup available.

Use `iobus_pci_driver_exec` to launch each isolated driver. Configure the
supervisor entry with UID/GID `- -` so it starts the launcher as root. The
launcher arguments are `UID GID DOMAIN BUS DEVICE FUNCTION BAR_MASK
DRIVER [ARG ...]`; numeric fields are decimal and BAR_MASK bit N permits BAR N. Before dropping privileges it binds the open descriptor
with `PCIOCUSERBIND` to that single PCI function, the target non-root UID, and
the permitted BAR mask. The kernel restricts every delegated ioctl to that UID,
rejects leases for other functions or BARs, and prevents another open file
from binding or leasing the same function concurrently. PCI enumeration and configuration
reads are scoped to the assigned BDF. The launcher then limits its ioctl allowlist to PCI
discovery, config reads, and leased BAR operations, then limits descriptor
rights to `CAP_IOCTL`, `CAP_FCNTL`, and `CAP_FSTAT` (no raw read/write, seek,
or mmap rights). It closes unrelated descriptors and clears supplementary
groups, drops GID/UID, then calls `execve()` with only the documented IOBus
environment variables. No unrelated launcher environment variables are inherited. Raw config writes and legacy BAR mapping
ioctls are not delegated.
The driver receives `IOBUS_PCI_FD=3` plus `IOBUS_PCI_DOMAIN`,
`IOBUS_PCI_BUS`, `IOBUS_PCI_DEVICE`, `IOBUS_PCI_FUNCTION`, and
`IOBUS_PCI_BAR_MASK`. It calls `IOBusPCIResourceOpenFD()` to acquire a BAR
lease. The resource library also exposes `IOBusPCIResourceEnumerate()` and
`IOBusPCIResourceReadConfig()` on the inherited descriptor, so driver code
does not need a separate discovery broker.

The kernel ties leases to the inherited open-file description. Resource
handles duplicate that description; when the driver process and its workers
exit, the final descriptor close triggers kernel lease cleanup. The driver
does not receive a raw BAR mapping and does not need direct `/dev/pci`
permissions.

The optional `iobus_pci_broker` remains available for diagnostics and
non-driver discovery clients. Its `/dev/pci` descriptor is restricted with
Capsicum to `PCIOCGETCONF` and `PCIOCREAD` and `CAP_IOCTL`; it exposes PCI
enumeration and bounded configuration reads only and cannot issue raw writes,
BAR leases, or mappings through that descriptor.

Example supervisor record (replace the UID/GID, paths, and driver program):

```text
intel-wifi 2101 /var/run/microx/intel/endpoint.sock - - /usr/local/sbin/iobus_pci_driver_exec 1101 1101 /usr/local/libexec/openlsd/intel-wifi-service /var/run/microx/intel/endpoint.sock 2101
```

Use a distinct non-root UID/GID for each driver service. The supervisor
configuration remains root-owned. The driver may also expose its own MicroX
service endpoint; unrelated services must not share its UID because the
current IPC peer check authenticates by effective UID.

This is not yet a complete hardware-driver framework. It provides no DMA
buffers or IOMMU domains, no user-space interrupt/MSI/MSI-X delivery, and no
firmware or power-management lifecycle. DMA- and interrupt-dependent drivers
such as Wi-Fi must remain in the kernel until those facilities are
implemented and tested.

## Service configuration

The supervisor accepts a configuration file owned by its effective UID and
not writable by group/other with `-c`. When started by the boot rc service,
that means a root-owned file. It is intentionally a simple whitespace-delimited format, not
a shell script:

```text
# name endpoint socket-path uid gid program [arg ...]
echo 1 /var/run/microx/echo/endpoint.sock 1001 1001 /usr/local/libexec/microx/echo /var/run/microx/echo/endpoint.sock 1
```

Use `-` for both UID and GID to retain the supervisor's credentials. Under the
boot rc service that means root, so use a dedicated non-root UID/GID for
untrusted or fault-prone services. Explicit UID/GID privilege dropping rejects
UID 0 or GID 0. Quoting,
variable expansion, and whitespace inside a field are not supported. The
parser rejects malformed records, embedded NUL bytes, duplicate service
names/endpoints/socket paths, more than 64 services, more than 128 fields per
record, and configuration files that are not regular files owned by the
effective user or are writable by group/other. A `#` token starts a comment,
including after a complete service record. Socket paths must be absolute
and cannot contain empty, `.` or `..` path components. All service records are loaded
and validated before the supervisor starts any child.

Each service's socket parent directory must already exist and be writable by
the service UID/GID. The supervisor rejects a non-sticky private directory
unless its owner/group match the service credentials and owner write/search
permissions are present. Create a private directory for each service and set
its ownership before enabling it. Root-owned sticky directories such as `/tmp`
are permitted for test and temporary endpoints. Every component of the socket parent path is opened without following symlinks and checked for unsafe group/world write permissions, except for root-owned sticky directories such as `/tmp`. The service verifies the bound socket owner and records its inode; shutdown removes only that exact socket, and a failed `bind()` never unlinks an existing path. The socket itself is created with mode 0600.

To enable the boot-time rc service, install the supervisor and rc script,
copy `/etc/microx/services.conf.example` to `/etc/microx/services.conf`, edit
the service table, then set
`microx_enable="YES"` in `/etc/rc.conf`. The rc service starts the supervisor
through `/usr/sbin/daemon`; SIGTERM/SIGINT cause the supervisor to stop its
service process groups during shutdown. It is disabled by default.

## Run one service manually

The original single-service command line remains supported:

```sh
./microx_supervisord echo 1 /var/run/microx/echo/endpoint.sock --uid 1001 --gid 1001 ./example_echo_service /var/run/microx/echo/endpoint.sock 1
```

The library API `microx_supervisor_run()` accepts up to 64 service
specifications for an embedding supervisor. The command-line defaults are a
250 ms restart delay and ten restarts per service.

## Service process and wire protocol

A service registers one endpoint ID and a request callback. See
`example_echo_service.c` for a complete echo endpoint. Clients call
`microx_call()` with an explicit timeout. The wire format contains a magic
value, protocol version, message type, endpoint, request ID, status, and payload
length. Integers are serialized in network byte order. The transport rejects
unknown versions and types, mismatched endpoints and request IDs, nonzero
request status fields, inconsistent reply/error status fields, truncated frames,
and payloads larger than 64 KiB. Malformed packets are rejected on their
connection without terminating the service process, so unrelated clients can
continue using the endpoint. Each request uses a new local socket
connection; the service handles requests serially. The caller's timeout
covers connection establishment, request transmission, and reply receipt as
one end-to-end deadline. Server replies use nonblocking sends with a five
second deadline so a peer that stops reading cannot indefinitely block the
service loop.

## Supervision and security boundary

The supervisor uses fork/exec and waitpid, gives each service a dedicated
process group, terminates leftover workers when a service exits, and restarts
Both the supervisor and service server explicitly unblock SIGINT/SIGTERM while active, then restore the caller's previous signal mask on return. Executed service processes start with a cleared signal mask so inherited blocked shutdown signals cannot disable cleanup.
a process after a configurable delay. It records each service socket's device
and inode while the child is running, and removes a stale path only if it still
matches the last observed socket inode; a path that has since changed is left
untouched. A nonzero
restart limit bounds the number of restarts for that service; a service
that cannot be started or exhausts its limit is logged to syslog and disabled
without stopping unrelated services. The supervisor uses a close-on-exec error
pipe to distinguish a successful `execve()` from a child setup or executable
failure, so missing or non-executable service binaries are rejected at startup
instead of being treated as healthy launches. The supervisor exits with an
error only after every configured service has become disabled. Zero means
unlimited restarts.
The command-line runner defaults to ten restarts. A service may be launched
under a dedicated UID/GID; the child clears supplementary groups before applying
the target GID/UID, then calls `execve()` with an explicit empty environment.
No supervisor environment variables are inherited by the service. The configuration format
has no environment-variable pass-through, so services should use absolute
executable paths and explicit arguments. Both sides of an IPC connection authenticate local peer credentials and
accept only a peer with the same effective UID. This is a same-UID boundary,
not a per-client capability or fine-grained ACL system. UID/GID dropping is not a
filesystem sandbox: services retain normal access to files permitted to that
identity and inherit the supervisor's working directory. Use separate service
accounts and filesystem permissions. Services that deliberately create a new
session can escape their supervisor's process group and need a separate
containment mechanism.

Handlers must validate operation-specific payloads and make restart recovery
idempotent. Health-check RPCs and durable service-state recovery are not
provided.

## Fault boundary

A service process crash is isolated from unrelated processes; the supervisor
can restart it without restarting those other services. The boot-time rc
integration starts the supervisor, but does not itself migrate existing BSD
kernel components into user space. The existing kern/, vm/, and kernel IPC
code still execute in the kernel address space. Scheduler, interrupt, core VM,
and kernel IPC failures can still panic or corrupt the kernel. System-level
isolation requires migrating eligible services one by one and replacing their
in-kernel implementations with tested RPC contracts.

## Modification and licensing notice

This IPC runtime is an OpenLSD addition. The surrounding microx source group
contains FreeBSD-derived files; their original copyright and license notices
remain applicable and must be retained. See `Arwin/XUL/COPYRIGHT` and
`Arwin/XUL/microx/MODIFICATIONS.md`.
