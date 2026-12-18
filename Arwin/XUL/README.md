# XUL Source Tree

XUL contains the imported FreeBSD-derived kernel, platform, and system source
tree used as the current low-level source base for OpenLSD. Its top-level
Makefiles and `share/mk` infrastructure remain in their upstream-oriented
layout to preserve existing build assumptions.

This directory is not, by itself, an OpenLSD kernel implementation. Imported
components require architecture selection, configuration, integration, and
validation before they can be treated as a supported OpenLSD system.

## Project groupings

| Path | Purpose | Status |
| --- | --- | --- |
| [microx/](microx/README.md) | Selected kernel services: scheduling, process/thread facilities, VM, and IPC | Curated source grouping; not a drop-in Mach implementation |
| [iobus/](iobus/README.md) | Device/driver infrastructure and I/O Bus interface scaffolding | Partial organization and declarations; integration remains |
| [launchp/](launchp/README.md) | Per-user disk application launch daemon and launcher client | C daemon and client; requires installed application bundles |

## Upstream source map

| Directory | Role |
| --- | --- |
| `bin/`, `sbin/`, `usr.bin/`, `usr.sbin/` | Base commands and system administration utilities |
| `include/` | System headers |
| `lib/` | Base libraries, including the microx user-space IPC runtime library |
| `libexec/` | Helper programs and service executables |
| `stand/` | Boot and standalone environment sources |
| `sys/` | Kernel, architecture, and device-driver source |
| `tools/`, `tests/` | Development tools and test suites |
| `etc/`, `share/` | Configuration templates and shared system data |
| `crypto/`, `secure/`, `cddl/`, `contrib/` | Security and third-party components; see local notices |

The [BSD user-space view](../bsd/README.md) groups selected source directories
without replacing their original locations here.

## Build and validation

The Makefiles in this directory are inherited from the FreeBSD source tree.
Their targets and variables retain upstream semantics. A successful upstream
build is not evidence that microx, I/O Bus, or the OpenLSD system integration is
complete. Before changing build logic, identify the intended host/target pair,
compiler and linker versions, kernel configuration, and required source
dependencies. Record reproducible commands and test results with changes.

## Source provenance and licensing

This tree contains FreeBSD-derived and potentially other third-party source.
See [COPYRIGHT](COPYRIGHT) and the license/readme files in individual
directories. Per-file and per-component terms may differ. Keep notices intact
unless a documented license review establishes a lawful reason to change them.
