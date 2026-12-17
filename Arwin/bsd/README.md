# BSD User-Space Source Collection

This directory presents an Arwin-oriented classification of selected
FreeBSD-derived user-space source: boot components, linkers, libraries,
daemons/helpers, and command-line utilities.

## Layout

| Path | Contents |
| --- | --- |
| `boot/stand/` | Boot loader and standalone boot-environment sources |
| `linker/lld/` | LLVM LLD linker sources |
| `linker/elftoolchain/` | ELF toolchain sources and utilities |
| `libraries/lib/` | Base user-space libraries |
| `daemons/libexec/` | Helper executables and service-related programs; not every entry is a daemon |
| `daemons/usr.sbin/` | System services and administration utilities; not every entry is a daemon |
| `cli/bin/` | Essential user commands |
| `cli/sbin/` | System administration commands |
| `cli/usr.bin/` | General user commands |
| `cli/build-tools/` | Source-tree build and maintenance utilities |

## Source relationship

The original source paths remain under [XUL/](../XUL/README.md) so the imported
FreeBSD build system can continue to use its expected directory layout. These
groupings are intended as an organizational view, not a second independent
implementation. When editing a component, identify its canonical upstream
path and keep any corresponding grouped view synchronized.

## Build and integration status

This collection is not yet a standalone OpenLSD userland. No claim is made
that these directories can be built, linked, installed, or booted together
without additional integration. A future Arwin build should define:
- target architectures and ABI;
- compiler, linker, sysroot, and bootstrap-tool versions;
- library dependency and link order;
- service startup and configuration contracts;
- installation paths, ownership, permissions, and packaging;
- smoke tests and reproducible build instructions.

## Licensing

The source is FreeBSD-derived and may include components under other licenses.
Retain applicable copyright and license notices. Consult each component's
local documentation and license before redistribution.
