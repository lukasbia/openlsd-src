# Lora Kernel Services

Lora is the OpenLSD source grouping for kernel services that cover selected
responsibilities commonly associated with the Mach layer in XNU. It is a
curated collection of FreeBSD-derived code, not a drop-in Mach implementation.

## Layout

| Path | Responsibility |
| --- | --- |
| `kern/` | Process and thread lifecycle, scheduling, context switching, synchronization, interrupts, timers, and resource management |
| `vm/` | VM maps/objects, page and pager mechanisms, physical memory, swapping, and allocator infrastructure |
| `ipc/` | Available BSD IPC facilities: System V IPC, POSIX message queues/semaphores/shared memory, pipes, event descriptors, and local sockets |
| `sys/` | Kernel interfaces and data structures used by these services |

## Compatibility boundaries

The presence of BSD IPC code does not provide Mach ports or Mach message
semantics. Likewise, BSD process/thread structures and VM interfaces are not
binary- or behavior-compatible with Mach task, thread, or VM APIs. Any
compatibility layer must define explicit contracts and implement the missing
semantics rather than relying on directory names.

Architecture-specific VM and pmap backends, dependencies, and original
FreeBSD build rules remain in their source locations under [XUL/sys](../sys).
The Lora grouping is for source organization and future integration; it does
not imply that the grouped files build as a separate subsystem.

## Engineering requirements

Before integrating a component, document its dependencies, initialization
order, locking rules, ownership/lifetime model, supported architectures, and
failure behavior. Add tests for concurrency and teardown paths, not only
successful operation. Keep changes to imported files minimal and traceable.

## Provenance and licensing

The source is FreeBSD-derived. Preserve upstream file headers and notices and
review the applicable terms in [XUL/COPYRIGHT](../COPYRIGHT) and local
component documentation before redistribution.
