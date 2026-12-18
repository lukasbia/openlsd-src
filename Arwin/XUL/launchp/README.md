# launchp

launchp is a per-user application launch daemon. The desktop shell sends an
application identifier over MicroX IPC. launchp looks up the installed bundle
on the mounted disk, validates its manifest and executable, starts the app
with the logged-in user's credentials, and returns its PID.

Default application catalogue: /Applications. Override with launchp -d.

Bundle layout:

    /Applications/Notes.app/launch.conf
    /Applications/Notes.app/bin/notes

launch.conf contains exactly one executable declaration:

    Executable=bin/notes

The identifier Notes resolves to Notes.app. Identifiers accept letters,
digits, dot, underscore and hyphen only. The manifest is data, not a script. It is limited to 4095 bytes, rejects embedded
NUL and malformed carriage returns, and accepts LF or CRLF line endings. The
executable path must be relative to the bundle. Absolute paths, parent
traversal, symlinks, writable-by-group/world files, set-ID executables, and non-regular
or non-executable targets are rejected. Requests cannot supply commands or
arguments; there is no shell invocation.

Start one daemon inside each logged-in user's session:

    /usr/sbin/launchp -s "$XDG_RUNTIME_DIR/launchp.sock" -d /Applications

The desktop icon handler invokes:

    /usr/bin/launchpctl open Notes

Desktop-shell implementations can also send a MicroX request directly using
launchp_protocol.h and microx_call(), with LAUNCHP_ENDPOINT and the per-user
launchp.sock path. The request contains only an application ID; executable
paths and arbitrary command arguments are never accepted.

The daemon runs applications as its own user and must not be run as root.
The socket is per-user and MicroX authenticates peer credentials. The daemon
reaps exited application processes without leaving SIGCHLD ignored in launched
applications, so applications retain normal child-process wait semantics.

The full XUL userland build installs the daemon as /usr/sbin/launchp and the
client as /usr/bin/launchpctl. The standalone Makefile under this directory
installs them under /usr/local/sbin and /usr/local/bin. Build standalone with
`make -C Arwin/XUL/launchp`; run `make -C Arwin/XUL/launchp test` for the
integration test. This is an OpenLSD addition, not a replacement for BSD init/rc.
