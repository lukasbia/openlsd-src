# microx Kernel Services

microx is the OpenLSD source grouping for kernel services that cover selected
responsibilities commonly associated with the Mach layer in XNU. It is a
curated collection of FreeBSD-derived code, not a drop-in Mach implementation.

## Layout

| Path | Responsibility |
| --- | --- |
| kern/ | Process and thread lifecycle, scheduling, context switching, synchronization, interrupts, timers, and resource management |
| vm/ | VM maps/objects, page and pager mechanisms, physical memory, swapping, and allocator infrastructure |
| ipc/ | Available BSD IPC facilities: System V IPC, POSIX message queues/semaphores/shared memory, pipes, event descriptors, and local sockets |
| service/ | User-process RPC transport, service entry-point API, and process supervisor |
| sys/ | Kernel interfaces and data structures used by these services |

## Fault isolation boundary

The existing BSD IPC facilities in ipc/ are kernel communication primitives;
they do not turn each source file into an independently protected component.
The kern/ and vm/ files execute in kernel privilege and share kernel address
space. A memory-corruption bug in one of them can still corrupt the kernel or
panic the machine.

The new service/ runtime provides a real process boundary for components
that are migrated into separate user processes. It implements a versioned
local RPC frame, bounded payloads, endpoint and request-ID validation,
request/reply/error messages, client timeouts, and a supervisor that detects
service exit, removes stale socket paths, and restarts services with a
configurable delay and restart limit. See service/README.md for the API and
current limitations.

This is the first isolation layer, not a completed microkernel conversion.
The runtime is not yet connected to the boot sequence, and no existing BSD
kernel subsystem has been migrated out of the kernel by this change. The
endpoint number is a routing ID rather than a cryptographic capability; local
socket permissions are mode 0600. Deployments should use separate OS
accounts and least-privilege filesystem/device access. The implementation does
not yet provide privilege dropping, per-client credential ACLs, concurrent
request dispatch, health-check RPCs, or durable service-state recovery.

Kernel-critical mechanisms such as scheduling, interrupt handling, core VM,
and kernel IPC remain trusted kernel components. A failure in those components
can still panic or corrupt the kernel. Moving an eligible service out of kernel
space requires replacing its in-kernel implementation with a defined RPC
contract and testing its failure and recovery behavior; merely wrapping kernel
C functions in messages is not isolation.

## Compatibility boundaries

The presence of BSD IPC code does not provide Mach ports or Mach message
semantics. Likewise, BSD process/thread structures and VM interfaces are not
binary- or behavior-compatible with Mach task, thread, or VM APIs. Any
compatibility layer must define explicit contracts and implement the missing
semantics rather than relying on directory names.

Architecture-specific VM and pmap backends, dependencies, and original
FreeBSD build rules remain in their source locations under XUL/sys. The microx
grouping is for source organization and future integration; it does not imply
that the grouped kernel files build as a separate subsystem.

## Engineering requirements

Before integrating a component, document its dependencies, initialization
order, locking rules, ownership/lifetime model, supported architectures, and
failure behavior. Add tests for concurrency, malformed messages, service
death, restart, and teardown paths. Keep changes to imported files minimal
and traceable.

## Provenance and licensing

The source is FreeBSD-derived. Preserve upstream file headers and notices and
review the applicable terms in XUL/COPYRIGHT and local component documentation
before redistribution.
