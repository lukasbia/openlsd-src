# microx user-space service IPC

This directory contains the user-process IPC/RPC runtime for microx. Each
service runs in its own operating-system process and communicates over a local
AF_UNIX SOCK_SEQPACKET endpoint. The supervisor monitors child processes and
restarts failed services according to their configured restart limits.

## Build and test

- `make` builds `libmicrox_service.a` and the `microx_supervisord` runner.
- `make example_echo_service` builds the sample service.
- `make test` builds and runs the transport and supervisor tests.
- `make clean` removes generated artifacts.

The implementation uses POSIX process and socket APIs available on FreeBSD and
Linux.

## Run a supervised service

Build the runner and sample service. Create a private runtime directory owned by UID/GID 1001 first, then run as root for UID/GID isolation:

```sh
./microx_supervisord echo 1 /var/run/microx/echo.sock --uid 1001 --gid 1001 ./example_echo_service /var/run/microx/echo.sock 1
```

Create a private, service-owned runtime directory before starting the runner.
The runner supervises one configured process. The library API
`microx_supervisor_run()` accepts up to 64 service specifications for an
embedding supervisor. Send SIGINT or SIGTERM to stop the runner. Service
arguments after the executable path are passed to that executable.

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

The supervisor uses fork/exec and waitpid, removes stale socket paths after
service exit, and restarts a process after a configurable delay. A nonzero
restart limit bounds the number of restarts; zero means unlimited restarts.
The command-line runner defaults to ten restarts.
SIGINT/SIGTERM causes the supervisor to terminate its children.

The socket is created with mode 0600. Run services under distinct OS accounts
and grant only the filesystem/device permissions they need. The endpoint number
is a routing identifier, not a cryptographic capability. This implementation
does not yet drop privileges, enforce per-client credential ACLs, provide
health-check RPCs, or recover durable service state. Service handlers must
validate operation-specific payloads and make restart recovery idempotent.

## Fault boundary

A service process crash is isolated from unrelated processes; the supervisor
can restart it without restarting those other services. This does not isolate
arbitrary kernel source files. The existing kern/, vm/, and kernel IPC code
still execute in the kernel address space. Scheduler, interrupt, core VM, and
kernel IPC failures can still panic or corrupt the kernel. The runtime is not
wired into boot, and no BSD kernel component has been migrated out of the
kernel. System-level isolation requires migrating services one by one and
replacing their in-kernel implementations with tested RPC contracts.

## Modification and licensing notice

This IPC runtime is an OpenLSD addition. The surrounding microx source group
contains FreeBSD-derived files; their original copyright and license notices
remain applicable and must be retained. See `Arwin/XUL/COPYRIGHT` and
`Arwin/XUL/microx/MODIFICATIONS.md`.
