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
| service/ | User-process RPC transport, service entry-point API, configuration-driven supervisor |
| sys/ | Kernel interfaces and data structures used by these services |

## Process isolation and boot integration

The service/ runtime provides a process boundary for components deliberately
migrated into separate user processes. It implements a versioned local RPC
frame, bounded payloads, endpoint and request-ID validation, request/reply/error
messages, client timeouts, peer-UID checks, and a supervisor that restarts
failed services. The supervisor loads a bounded, whitespace-delimited service
table from a protected configuration file. Service processes can run under
dedicated UIDs/GIDs with supplementary groups reset before dropping privileges.

The IPC API is built and installed as `libmicrox_service` with
`/usr/include/microx_service.h` through `lib/libmicrox_service`. The supervisor
is built as `/usr/sbin/microx_supervisord` through `libexec/microx`. The `/etc/rc.d/microx` service starts it at boot when
`microx_enable="YES"` is set in rc.conf. It is disabled by default; the
administrator must create `/etc/microx/services.conf`, provision each service's
runtime directory and permissions, and install the service executables.

This is not a completed microkernel conversion. Boot can now launch and
supervise configured user processes, but no existing BSD kernel subsystem has
yet been migrated out of the kernel. The endpoint number is a routing ID rather
than a cryptographic capability. Peer authentication is same-effective-UID
only; per-client ACLs, health-check RPCs, and durable service-state recovery are
not provided.

The kern/ and vm/ files execute in kernel privilege and share kernel address
space. Kernel-critical mechanisms such as scheduling, interrupt handling, core
VM, and kernel IPC remain trusted kernel components. A memory-corruption bug
in those components can still corrupt the kernel or panic the machine.
Wrapping kernel C functions in messages does not provide isolation; migration
requires replacing an in-kernel implementation with a defined RPC contract.

## Compatibility boundaries

The presence of BSD IPC code does not provide Mach ports or Mach message
semantics. BSD process/thread structures and VM interfaces are not binary- or
behavior-compatible with Mach task, thread, or VM APIs. Any compatibility
layer must define explicit contracts and implement missing semantics.

Architecture-specific VM and pmap backends, dependencies, and original
FreeBSD build rules remain in their source locations under XUL/sys. The microx
grouping is for source organization and future integration; it does not imply
that the grouped kernel files build as a separate subsystem.

## Modification and licensing notice

This source tree has been modified for OpenLSD. See [MODIFICATIONS.md](MODIFICATIONS.md)
for the scope of project changes and third-party provenance. Preserve upstream
file headers and notices. Consult XUL/COPYRIGHT and each component's license
before redistribution. The OpenLSD modification notice does not replace or
supersede any upstream license or copyright notice.
