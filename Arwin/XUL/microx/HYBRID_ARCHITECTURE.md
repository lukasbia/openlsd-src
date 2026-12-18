# OpenLSD Hybrid Kernel Architecture

## Objective

OpenLSD is hybrid, not IPC-only and not monolithic-only. A subsystem may run
inside the kernel, in a supervised user process, or as a split implementation.
Choose based on trust, failure containment, privilege requirements, latency,
and maintainability.

## Placement rules

| Workload | Default placement | Reason |
| --- | --- | --- |
| Scheduler, context switch, interrupt entry/exit | Kernel | Must operate on privileged machine state with very low latency |
| Core VM, page tables, physical allocator | Kernel | Fundamental memory-safety and execution invariants |
| Spinlocks, low-level synchronization, syscall entry | Kernel | Used by core kernel paths and cannot depend on user scheduling |
| Boot-critical device discovery and minimal console/storage path | Kernel initially | Must be available before user services can start |
| Complex device-specific policy and parsers | IPC service when resources can be mediated | Fault containment for complex, less-trusted code |
| Firmware loading and validation | User-space service with narrow kernel interface | Parsing and policy are isolated; privileged transfer remains checked |
| Network configuration, routing policy, name services | IPC services | Independent control-plane daemons |
| High-throughput packet fast path | Kernel or hybrid | Avoid per-packet IPC overhead; move control plane out |
| Filesystem namespace, mount policy, complex format parsers | Hybrid or IPC | Keep minimal VFS/block primitives privileged; isolate parsers where feasible |
| Storage and block I/O | Hybrid | Kernel owns DMA/interrupt completion; user services may own policy and recovery |
| PCI/USB enumeration and resource arbitration | Hybrid | Kernel validates and owns resources; user-space brokers handle policy |
| Wi-Fi and other DMA/interrupt-heavy drivers | Kernel until safe mediation exists | Requires IOMMU/DMA buffers and interrupt delivery before isolation |
| Logging, service discovery, configuration, monitoring | IPC services | Not on critical execution paths |

This table is guidance, not an assertion that each user-space service or
kernel interface already exists.

## System-wide messaging policy

All project-owned cross-subsystem service boundaries use versioned message
operations. A local function call may implement work inside one declared
component, but it does not replace the message contract between components.
Each operation has one declared transport policy; callers cannot choose a
weaker route at runtime.

| Mode | Dispatch | Use when | Isolation |
| --- | --- | --- | --- |
| Kernel-local fast | Typed in-kernel dispatch; bounded messages, with deferred work queued only when needed | The handler is small, trusted, safe to keep in shared kernel space, and measured latency makes an IPC hop too costly | None. The handler shares kernel privilege and address space; a fault can panic or corrupt the kernel |
| Isolated IPC | Validated endpoint request/reply to a supervised user process | Code is complex, parses untrusted data, changes often, or needs independent restart and fault containment | Process boundary, subject to kernel validation, authorization, and resource mediation |
| Split hybrid | Kernel-local bounded data path plus IPC for policy, parsing, configuration, or recovery | Fast privileged operations must continue while complex decisions remain outside the kernel | Only the out-of-process part is fault-isolated; the kernel part remains trusted |

Use kernel-local mode only when all three conditions hold: the handler is
simple and trusted, it can safely run with kernel privilege, and profiling
shows that an IPC hop materially harms a required fast path. If any condition
fails, use isolated IPC or a split design. "Safe" means suitable for the
kernel's trusted computing base, not merely that the handler usually works.
Kernel-local dispatch is messaging for interface consistency and speed; it is
not IPC and must never be described as fault isolation.

The operation definition is independent of transport. It specifies a stable
operation ID and version, fixed-width fields, byte order, maximum sizes,
authorization, ownership/lifetime, deadlines, cancellation, and error results.
The kernel-local backend uses typed bounded structures; the IPC backend uses a
validated wire representation and explicit buffer grants where sharing is
required. Both enforce the same operation semantics and privilege checks.
Endpoints and route names are identifiers, not capabilities.

Transport selection is part of the service/interface definition, reviewed with
the subsystem's threat model and performance data. An IPC failure must not
silently retry through a more privileged kernel-local handler. Any migration
fallback is explicit, temporary, and controlled by system policy, never by an
untrusted caller. Messages from user processes remain untrusted even when they
target a kernel-local operation.


## Execution models

### Kernel-resident (monolithic)

Use for small, trusted, latency-critical mechanisms and code that must directly
operate on privileged CPU/device state. Keep interfaces narrow and validate
all inputs. Monolithic placement is not permission to put complex untrusted
parsers or policy engines in kernel space.

### Out-of-process (IPC)

Use MicroX IPC for independently restartable services. Define a versioned
protocol and explicit endpoint authorization. Bound message sizes, queue
depths, allocations, and execution time. Treat every message as untrusted.
A service must not receive unrestricted kernel or device access.

### Split (hybrid)

Keep the minimum privileged mechanism in the kernel and move policy,
parsing, orchestration, and recovery into a user process. Examples:

- Network: kernel packet path and NIC DMA/interrupt handling; user-space
  configuration, routing policy, and control protocols.
- Storage: kernel block completion and DMA; user-space volume management,
  filesystem checking, and complex format parsing where the VFS contract allows.
- Devices: kernel bus/resource primitives; user-space matching, firmware
  parsing, and driver policy behind validated resource APIs.
- Filesystems: kernel VFS and cache primitives; user-space filesystem servers
  only when the required mount, page-cache, and I/O contracts are implemented.

## Required IPC contract properties

1. Versioned wire format with fixed-width fields and explicit byte order.
2. Maximum message size, queue depth, outstanding requests, and allocation.
3. Endpoint identity plus per-operation authorization; endpoint numbers alone
   are routing identifiers, not capabilities.
4. Kernel-side validation of every resource request and every length/offset.
5. Explicit ownership and lifetime for buffers, handles, DMA mappings, and
   device resources.
6. Timeouts, cancellation, duplicate/replay handling where relevant, and
   deterministic error replies.
7. Service restart policy, dependency handling, and a defined device/resource
   cleanup or quarantine path after a crash.
8. No direct kernel pointers or unrestricted physical memory access across IPC.

## Migration procedure

1. Map the subsystem's current call graph, privileged operations, and hot paths.
2. Identify the smallest stable interface and classify each operation as
   kernel-only, IPC-safe, or hybrid.
3. Implement and test the IPC contract without deleting the working kernel path.
4. Add kernel-side authorization, bounds checks, and resource lifetime handling.
5. Add service supervision, dependency ordering, crash cleanup, and telemetry.
6. Exercise malformed messages, service crashes, timeouts, restart storms,
   resource exhaustion, and concurrent teardown.
7. Benchmark latency and throughput on x86-64 and ARM64.
8. Enable the new path behind a configuration switch; retain a fallback until
   reliability and performance criteria pass.
9. Migrate one subsystem at a time. Never perform a tree-wide rewrite.

## Current implementation boundary

MicroX currently provides a user-process RPC transport and supervisor. This
provides a foundation for services, not automatic conversion of existing
kernel subsystems. Existing BSD kernel code under `kern/`, `vm/`, and related
areas remains kernel-resident until a concrete replacement and integration
have been implemented and tested. The PCI broker/resource work is an early
hybrid example, but DMA and interrupt-dependent driver isolation is not yet
complete.

There is not yet a system-wide operation registry or dual-backend dispatcher.
The existing BSD IPC primitives and `libmicrox_service` RPC are separate
facilities; they do not automatically share operation definitions or select a
kernel-local versus isolated route. MSG-01 records the policy; MSG-02 and
MSG-03 in `PROJECT_TASKS.md` track implementation and system-wide migration. The policy above describes the target architecture, not a
claim that the repository already uses both messaging modes throughout.

## Modification notice

This document is an OpenLSD project addition to a modified FreeBSD-derived
source tree. It does not replace upstream copyright notices or licenses.
