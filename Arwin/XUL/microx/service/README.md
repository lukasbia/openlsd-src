# microx user-space service IPC

This directory contains the first executable fault-containment layer for
microx. A service runs in its own process and communicates over a local AF_UNIX
SOCK_SEQPACKET endpoint. The supervisor is a separate process and restarts a
service when it exits.

## Build and test

Run make to build libmicrox_service.a, or make test to build and run the
transport and supervisor tests. The implementation uses POSIX process and
socket APIs available on FreeBSD and Linux.

## Service process

A service registers one endpoint ID and a request callback. See
example_echo_service.c for a complete echo endpoint. Clients call microx_call()
with an explicit timeout. The wire format has a magic value, protocol version,
message type, endpoint, request ID, status, and payload length. Integers are
serialized in network byte order. The transport rejects unknown versions and
types, mismatched endpoints and request IDs, truncated frames, and payloads
larger than 64 KiB. Each request uses a new local socket connection; the
service handles requests serially in this initial version.

## Supervision

microx_supervisor_run() starts each configured service with fork() and execv(),
detects process exit with waitpid(), removes a stale endpoint pathname, and
restarts the service after a configurable delay. A restart limit can be
configured per service; zero means unlimited restarts. SIGINT/SIGTERM stops
the supervisor and terminates its child processes.

The socket is created with mode 0600. Deploy services under distinct OS user
accounts and give each service only the filesystem/device permissions it needs.
The endpoint number is a routing identifier, not a cryptographic capability;
this initial implementation relies on local socket permissions and OS process
isolation. It does not yet provide a privilege-dropping policy, per-client
credential ACLs, concurrent request dispatch, durable state recovery, or
health-check RPCs. Services must validate their own operation-specific payloads
and make restart/recovery idempotent.

## Fault boundary

A service crash or memory fault is confined to that service process; the
supervisor can restart it without restarting unrelated service processes.
This does not isolate arbitrary kernel source files. The existing kern/, vm/,
and kernel IPC code still execute in the kernel address space. Scheduler,
interrupt, core VM, and kernel IPC failures can still panic or corrupt the
kernel. The new runtime is not yet wired into the boot sequence, and no existing
BSD kernel component has been moved out of the kernel by this change. Migration
must happen service by service, with a defined RPC contract and replacement of
the original in-kernel implementation before claiming system-level isolation.
