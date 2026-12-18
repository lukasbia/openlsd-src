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

## Hybrid execution policy

OpenLSD uses a hybrid kernel architecture. IPC and in-kernel execution are
both first-class options; neither is mandatory for every subsystem. Choose the
least complex boundary that meets the subsystem's safety, latency, and hardware
requirements.

- Keep trusted, performance-critical, tightly coupled mechanisms in kernel
  space when their invariants require privileged execution or when IPC would
  add unacceptable latency. Examples include scheduling, context switching,
  interrupt entry/exit, core VM/page-table operations, low-level locking, and
  boot-critical paths.
- Prefer a separate user process communicating through MicroX IPC for
  complex or less-trusted code whose failure should not corrupt the kernel.
  Examples include parsers, protocol/control daemons, device firmware loaders,
  policy engines, and drivers only when their DMA, interrupt, and resource
  interfaces are safely mediated.
- Use a hybrid split when a fast privileged data path is needed but complex
  policy, parsing, management, or recovery can run out of process. Keep the
  narrow privileged mechanism in the kernel and send bounded requests/events
  to the user-space component.
- Do not move code to IPC merely to make it look microkernel-like. Do not keep
  unsafe code in the kernel merely to avoid refactoring. Measure hot paths and
  define the trust boundary before moving code.

Every IPC boundary must have a versioned contract, strict message and resource
bounds, caller authorization, explicit ownership/lifetime rules, timeout and
cancellation behavior, and a defined failure/restart policy. Validate all
inputs again in the privileged kernel endpoint; a user-space broker is not a
security boundary if the kernel trusts its requests blindly. Never expose raw
physical memory, unrestricted DMA, arbitrary kernel pointers, or unrestricted
device register access to a service.

Migration is incremental: preserve the existing monolithic implementation
until the replacement IPC path is complete and tested, then switch one
subsystem at a time. Keep a safe fallback where practical. A service crash must
not take down unrelated services or the kernel. Do not claim isolation for a
component that still executes its implementation in kernel address space.

The initial placement guide is maintained in
[HYBRID_ARCHITECTURE.md](HYBRID_ARCHITECTURE.md). It is a design policy, not
a claim that all listed services have already been migrated.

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
