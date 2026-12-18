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
digits, dot, underscore and hyphen only. The manifest is data, not a script.
The executable path must be relative to the bundle. Absolute paths, parent
traversal, symlinks, writable-by-group/world files, and non-regular or
non-executable targets are rejected. Requests cannot supply commands or
arguments; there is no shell invocation.

Start one daemon inside each logged-in user's session:

    launchp -s "$XDG_RUNTIME_DIR/launchp.sock" -d /Applications

The desktop icon handler invokes:

    launchpctl open Notes

The daemon runs applications as its own user and must not be run as root.
The socket is per-user and MicroX authenticates peer credentials.

Build in the FreeBSD/OpenLSD source environment from Arwin/XUL/launchp.
This is an OpenLSD addition, not a replacement for BSD init/rc.
