# BSD User Space

This directory groups the FreeBSD-derived user-space components used by Argon.

The source trees below are shared Git tree objects also retained at their original
locations under `XUL/`. Keeping those original paths intact avoids breaking the
imported FreeBSD build layout while providing a clear Argon-facing organization.

## Layout

- `boot/stand` — boot loader and standalone boot environment.
- `linker/lld` — LLVM LLD linker sources.
- `linker/elftoolchain` — ELF toolchain sources, including linker-related tools.
- `libraries/lib` — base user-space libraries.
- `daemons/libexec` — system daemons and privileged helper programs.
- `daemons/usr.sbin` — system services and system-administration utilities.
- `cli/bin` — essential user commands.
- `cli/sbin` — system administration commands.
- `cli/usr.bin` — general user commands.
- `cli/build-tools` — source-tree build and maintenance tools.

These are source groupings, not a claim that every program in a directory is a
daemon or that the components are already integrated into an Argon userland.
FreeBSD-derived files retain their applicable copyright and license terms.
