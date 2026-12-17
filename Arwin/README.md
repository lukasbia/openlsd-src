# Arwin

Arwin is the top-level source collection for OpenLSD. It separates the imported
kernel/source tree from the organized BSD user-space collection.

## Components

| Path | Responsibility | Current status |
| --- | --- | --- |
| [XUL/](XUL/README.md) | Kernel/source tree, imported platform code, and upstream build infrastructure | FreeBSD-derived source base with project-specific groupings |
| [bsd/](bsd/README.md) | Boot, linking, libraries, daemons, and command-line source groupings | Organizational view; not yet a standalone userland build |

## Relationship between XUL and bsd

The `bsd/` directory is an Arwin-facing classification of selected BSD
user-space source. Its source content is also retained in the original
locations under `XUL/` to preserve upstream path assumptions and build rules.
Treat the two locations as coordinated views of the same source collection;
avoid making divergent edits to corresponding copies.

## Integration boundaries

- XUL's inherited build system has not been converted into an Arwin build.
- Lora and IDS Kit are project-level source groupings and interface work; their
  presence does not imply completed subsystem integration.
- Boot, linker, library, daemon, and CLI components still require dependency,
  configuration, and target integration before they form a usable userland.

## Licensing

Much of the source is derived from FreeBSD and other upstream projects.
Renaming directories or modifying files does not transfer copyright or remove
license obligations. Preserve applicable notices and review each component's
license before redistribution.
