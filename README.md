# Lora

Lora is the kernel-services layer for OpenLSD. This directory groups the FreeBSD-derived source components that cover responsibilities commonly provided by the Mach layer in XNU.

## Layout

- `kern/` — process/task lifecycle, threads, context switching, scheduling, interrupt handling, timers, synchronization, and resource management.
- `vm/` — virtual memory maps and objects, page management, faults, pagers, physical memory, swapping, and allocator infrastructure.
- `ipc/` — available FreeBSD IPC mechanisms: System V IPC, POSIX message queues/semaphores/shared memory, pipes, event descriptors, and local sockets.
- `sys/` — kernel interfaces and data structures used by the grouped services.

## Scope and compatibility

This is a curated source grouping, not a drop-in Mach implementation. FreeBSD does not provide Mach ports/message IPC or Mach task/thread APIs with identical semantics; the IPC files here are the closest existing BSD facilities, not an implementation of Mach IPC. Architecture-specific VM/pmap backends and the original FreeBSD build graph remain in their source locations under `XUL/sys`.

The original source files remain under `XUL/sys` so the imported FreeBSD tree and its build paths are not disrupted. Lora is a separate, source-preserving collection for future integration and replacement work. Build integration and API adaptation are not implied by this directory.

Files retain their original source contents and licensing notices. Consult the applicable upstream license and per-file notices before modifying or redistributing them.
