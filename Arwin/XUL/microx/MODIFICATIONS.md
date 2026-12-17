# OpenLSD modification notice

This repository contains a modified operating-system source tree based in part
on FreeBSD. The source has been reorganized, renamed, integrated, and extended
for the OpenLSD project. It is not an unmodified FreeBSD distribution.

## Scope of modifications

OpenLSD-specific work includes, as applicable:

- repository and source-tree reorganization under `Arwin/XUL`;
- the `microx` source grouping and its integration boundaries;
- the user-process IPC/RPC transport, service API, supervisor, example service,
  and tests in `microx/service/`;
- OpenLSD-specific interfaces, drivers, build integration, and other changes
  identified by their source files and commit history.

The exact changes to any individual file are recorded in that file's source
history and, where applicable, its modification notice.

## Third-party provenance and rights

Files originating from FreeBSD or other third-party projects remain subject to
their original copyright notices, license terms, attribution requirements, and
disclaimers. Those notices are not replaced by this project notice. In
particular, consult `Arwin/XUL/COPYRIGHT` and the individual file headers,
component license files, and upstream notices before copying, modifying, or
redistributing any portion.

OpenLSD does not claim authorship or exclusive ownership of third-party code
merely because it has been renamed, reorganized, or modified. OpenLSD-specific
original contributions are identified by their own copyright and license
headers.

## Modification identification

Unless a file says otherwise, the presence of this notice means the repository
as a whole has been modified from its upstream sources; it does not assert that
every file has been modified. Imported files may remain unchanged. Consult the
file-level diff and provenance to determine the changes made to a particular
file.
