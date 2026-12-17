# I/O Bus

I/O Bus is XUL's device and driver infrastructure. The tree combines an
imported FreeBSD support foundation with project-specific interface
declarations and locations for native XUL drivers.

## Directory layout

| Path | Responsibility | Status |
| --- | --- | --- |
| `Kernel/` | Registry and user-client interface declarations, NewBus foundation, and platform support | Partial scaffolding and imported support |
| `drivers/` | XUL hardware-specific drivers (network, graphics, audio, storage, input, and peripherals) | Native driver development |
| `kern/` | Supporting kernel facilities such as interrupts, locks, DMA, resources, and task queues | FreeBSD-derived support sources |
| `sys/` | Kernel interfaces and supporting headers | FreeBSD-derived support headers |
| `libkern/` | General and architecture-specific kernel routines | Imported support sources |
| `libsa/` | Standalone support library | Imported support sources |

## Kernel interfaces

See [Kernel/README.md](Kernel/README.md) for the current declarations and
implementation status of IORegistry, IORegistryEntry, IOUserClient, and
IOConnectCallMethod. These declarations establish design boundaries only;
they are not complete implementations or a promise of Apple I/O Kit ABI/API
compatibility.

## Integration requirements

Before I/O Bus can be considered operational, the project must define and
implement:
1. Registry object lifetime, ownership, synchronization, matching, and property semantics.
2. Driver discovery, probe/attach/detach lifecycle, and dependency ordering.
3. Resource allocation and release for interrupts, memory, DMA, and bus access.
4. User-client authorization, input validation, transport, and teardown.
5. Build integration, architecture support, and automated lifecycle/error-path tests.

The imported NewBus code is a possible foundation, not an I/O Bus-native
registry implementation. Preserve upstream semantics and notices while
adapting it.

## Provenance

Imported files remain FreeBSD-derived. Review [XUL/COPYRIGHT](../COPYRIGHT)
and the applicable per-file and per-directory notices. New XUL code should
be clearly distinguishable from imported code and carry its own documented
provenance.
