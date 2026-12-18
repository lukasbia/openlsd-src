# OpenLSD Source

OpenLSD is an operating-system source project organized around the **Arwin**
source collection. The repository currently contains imported FreeBSD-derived
source and project-specific organization and interface scaffolding.

## Repository layout

```text
Arwin/
├── XUL/   Kernel and imported FreeBSD source/build tree
└── bsd/   Organized view of selected BSD user-space components
```

- [Arwin source collection](Arwin/README.md)
- [XUL kernel/source tree](Arwin/XUL/README.md)
- [launchp interface startup service](Arwin/XUL/launchp/README.md)
- [BSD user-space collection](Arwin/bsd/README.md)
- [Lora kernel-services grouping](Arwin/XUL/Lora/README.md)
- [IDS Kit device infrastructure](Arwin/XUL/idskit/README.md)

## Current engineering status

This repository is a source-integration workspace, not a claim of a complete,
bootable, or release-ready operating system. Directory organization and API
headers do not by themselves provide a working kernel, driver stack, boot
sequence, userland, or ABI.

The imported source retains upstream dependencies, build assumptions, and
applicable copyright and license terms. Read the relevant per-directory
notices before modifying or redistributing source. Project-specific changes
should be clearly separated from unmodified upstream code.

## Build guidance

The build system under `Arwin/XUL` is inherited from the FreeBSD source tree.
Do not assume that a normal FreeBSD `buildworld` or `buildkernel` invocation
produces a working OpenLSD image. The Arwin groupings are organizational and
are not yet a unified build graph. Establish and document a supported host,
target architecture, toolchain, configuration, and integration path before
attempting a full-system build.

## Development principles

1. Preserve upstream source and its license notices.
2. Keep project-specific interfaces and implementations clearly identified.
3. Avoid claiming compatibility until behavior and ABI are implemented and tested.
4. Add tests and build validation with each functional subsystem change.
5. Document integration status, dependencies, and known limitations.
