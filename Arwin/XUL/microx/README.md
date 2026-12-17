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

The service/ runtime provides a process boundary for components migrated into
separate user processes. It implements a versioned local RPC frame, bounded
payloads, endpoint and request-ID validation, request/reply/error messages,
client timeouts, and a supervisor that detects service exit and restarts
services with a configurable delay and restart limit.

This is not a completed microkernel conversion. The runtime is not connected
to the system boot sequence, and no existing BSD kernel subsystem has been
migrated out of the kernel. The endpoint number is a routing ID rather than a cryptographic capability.
The service transport checks local peer credentials and permits clients with
the same effective UID as the service. The supervisor supports dropping a
service into a dedicated UID/GID, including resetting supplementary groups.
Health-check RPCs and durable service-state recovery are not provided.

Kernel-critical mechanisms such as scheduling, interrupt handling, core VM,
and kernel IPC remain trusted kernel components. A failure in those components
can still panic or corrupt the kernel. Moving an eligible service out of kernel
space requires replacing its in-kernel implementation with a defined RPC
contract and testing failure and recovery behavior; wrapping kernel C functions
in messages does not provide isolation.

## Compatibility boundaries

The presence of BSD IPC code does not provide Mach ports or Mach message
semantics. BSD process/thread structures and VM interfaces are not binary- or
behavior-compatible with Mach task, thread, or VM APIs. Any compatibility
layer must define explicit contracts and implement missing semantics.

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

## Modification and licensing notice

This source tree has been modified for OpenLSD. See [MODIFICATIONS.md](MODIFICATIONS.md)
for the scope of project changes and third-party provenance. Preserve upstream
file headers and notices. Consult XUL/COPYRIGHT and each component's license
before redistribution. The OpenLSD modification notice does not replace or
supersede any upstream license or copyright notice.
