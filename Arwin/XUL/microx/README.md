# microx Kernel Services

microx is the OpenLSD source grouping for kernel services that cover selected
responsibilities commonly associated with the Mach layer in XNU. It is a
curated collection of FreeBSD-derived code, not a drop-in Mach implementation.

## Layout

| Path | Responsibility |
| --- | --- |
| `kern/` | Process and thread lifecycle, scheduling, context switching, synchronization, interrupts, timers, and resource management |
| `vm/` | VM maps/objects, page and pager mechanisms, physical memory, swapping, and allocator infrastructure |
| `ipc/` | Available BSD IPC facilities: System V IPC, POSIX message queues/semaphores/shared memory, pipes, event descriptors, and local sockets |
| `sys/` | Kernel interfaces and data structures used by these services |

## Fault isolation boundary

The IPC facilities in this tree provide communication primitives; they do not
turn each source file into an independently protected component. These
`kern/` and `vm/` files execute in kernel privilege and share kernel address
space. A kernel memory-corruption bug in one of them can still corrupt the
kernel or panic the machine, regardless of whether callers also use messages.

Fault containment requires moving eligible, non-core services into separate
user processes and making them communicate through a validated IPC protocol.
The protocol must use versioned message headers, bounded payloads, explicit
request IDs, capability-checked endpoints, timeouts, cancellation, and
well-defined error replies. The supervisor must detect process death, revoke
the failed endpoint, and restart a service without restarting unrelated
services. Kernel-critical mechanisms such as scheduling, interrupt handling,
core VM, and the IPC transport remain trusted kernel components; they cannot
be isolated by simply wrapping their existing C functions in messages.

The existing BSD POSIX/System V IPC implementations are general-purpose IPC
primitives, not a complete service-RPC framework or service supervisor.
Do not claim per-file fault isolation until services have actually been split
into protected processes and failure/restart behavior has been tested.

## Compatibility boundaries

The presence of BSD IPC code does not provide Mach ports or Mach message
semantics. Likewise, BSD process/thread structures and VM interfaces are not
binary- or behavior-compatible with Mach task, thread, or VM APIs. Any
compatibility layer must define explicit contracts and implement the missing
semantics rather than relying on directory names.

Architecture-specific VM and pmap backends, dependencies, and original
FreeBSD build rules remain in their source locations under [XUL/sys](../sys).
The microx grouping is for source organization and future integration; it does
not imply that the grouped files build as a separate subsystem.

## Engineering requirements

Before integrating a component, document its dependencies, initialization
order, locking rules, ownership/lifetime model, supported architectures, and
failure behavior. Add tests for concurrency, malformed messages, service
death, restart, and teardown paths. Keep changes to imported files minimal
and traceable.

## Provenance and licensing

The source is FreeBSD-derived. Preserve upstream file headers and notices and
review the applicable terms in [XUL/COPYRIGHT](../COPYRIGHT) and local
component documentation before redistribution.
