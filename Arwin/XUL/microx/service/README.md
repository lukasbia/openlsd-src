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
- On FreeBSD, `make libiobus_pci_resource.a` builds the direct per-open PCI BAR lease client library.
- `make test` builds and runs transport, restart-limit, configuration, and
fault-injection and IOBus PCI protocol tests. The fault-injection test kills
one service process and checks that its peer and supervisor remain responsive
while the failed service is restarted and the surviving worker process is
terminated.
- `make clean` removes generated artifacts.


## PCI BAR resource leases

The FreeBSD-only `libiobus_pci_resource.a` library wraps the kernel's
per-open PCI BAR lease ioctls. A driver service opens `/dev/pci`, reserves an
unattached device BAR, performs bounded register reads/writes, and releases
the lease. The kernel pins the NewBus device while a lease exists and
automatically releases remaining leases when the descriptor closes.

Use a separate UID for each driver service and grant that UID access to
`/dev/pci` through a restrictive devfs rule. Do not share the same UID between
unrelated drivers. The legacy PCI configuration write ioctl remains restricted
to `PRIV_DRIVER`; the lease API does not grant that privilege.

This API is only for BAR register access. It does not provide DMA or
interrupt/MSI/MSI-X isolation and is not enough to run a Wi-Fi driver outside
the kernel. See `Arwin/XUL/iobus/Kernel/Support/pci/README.md` for its exact
limits and the remaining work.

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
parser rejects malformed records, more than 64 services, more than 128 fields
per record, and configuration files that are not regular files owned by the
effective user or are writable by group/other. All service records are loaded
and validated before the supervisor starts any child.

Each service's socket parent directory must already exist and be writable by
the service UID/GID. Create a private directory for each service and set its
ownership before enabling it. The socket parent directory must not be group/world-writable, except for a root-owned sticky directory such as `/tmp`. The service verifies the bound socket owner and records its inode; shutdown removes only that exact socket, and a failed `bind()` never unlinks an existing path. The socket itself is created with mode 0600.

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
unknown versions and types, mismatched endpoints and request IDs, truncated
frames, and payloads larger than 64 KiB. Each request uses a new local socket
connection; the service handles requests serially.

## Supervision and security boundary

The supervisor uses fork/exec and waitpid, gives each service a dedicated
process group, terminates leftover workers when a service exits, removes stale
socket paths, and restarts a process after a configurable delay. A nonzero
restart limit bounds the number of restarts; zero means unlimited restarts.
The command-line runner defaults to ten restarts. A service may be launched
under a dedicated UID/GID; supplementary groups are reset before setgid/setuid.
The IPC server authenticates local peers and accepts only clients with the
same effective UID as the service. This is a same-UID boundary, not a
per-client capability or fine-grained ACL system. Services that deliberately
create a new session can escape their supervisor's process group and need a
separate containment mechanism.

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
