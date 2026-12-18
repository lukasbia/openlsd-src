# launchp

`launchp` is the OpenLSD user-interface launch service. It is deliberately
separate from PID 1 and the inherited FreeBSD startup implementation.

## Startup flow

1. The existing init process performs its normal single-user/multi-user state
   transitions and invokes the existing `/etc/rc` startup sequence.
2. The rc ordering system starts `launchp` after the `LOGIN` dependency.
3. The rc service validates the configured account and absolute executable.
4. FreeBSD `daemon(8)` runs the launcher as the configured non-root account,
   tracks launcher and supervisor PIDs separately, and restarts a failed session
   up to ten times with a delay.
5. The launcher starts the interface as a child, forwards shutdown signals, and
   waits for the interface to exit.

## Configuration

Copy `/usr/local/etc/launchp.conf.sample` to
`/usr/local/etc/launchp.conf`. Set the service enable flag in `rc.conf`
with `sysrc launchp_enable=YES`, and set these values in
`/usr/local/etc/launchp.conf`:

- `launchp_session_user` to an existing non-root account
- `launchp_command` to the absolute path of the installed interface
- `launchp_args` optionally to whitespace-delimited arguments
- `launchp_environment` optionally to environment assignments for the display session

For graphical sessions, configure the display server's required variables (for
example `DISPLAY` and `XAUTHORITY` for X11, or `XDG_RUNTIME_DIR` and
`WAYLAND_DISPLAY` for Wayland). The rc service passes `launchp_environment` to
the launcher. The launcher validates whitespace-delimited `NAME=VALUE`
assignments, rejects reserved internal names, and exports values literally
before executing the interface. Values cannot contain whitespace. The rc
configuration file is sourced as shell by the privileged service, so it must
remain root-owned, trusted, and not group/world writable.

The configuration file must be root-owned and not group/world writable. The
service is disabled by default. An unset or invalid executable fails without
preventing the rest of the boot sequence from completing.

`launchp_session_user` is intentionally distinct from `launchp_user`: FreeBSD
`rc.subr` treats the latter as the account for the service command itself. The
daemon must remain privileged to manage its supervisor pidfile; `daemon -u`
drops privileges only for the interface process.

## Install and enable

After building and installing the OpenLSD rc files, create the protected
configuration file and set the required account and interface executable:

```sh
install -o root -g wheel -m 600 /usr/local/etc/launchp.conf.sample /usr/local/etc/launchp.conf
# Edit launchp_session_user, launchp_command, and any required session environment.
sysrc launchp_enable=YES
service launchp start
service launchp status
```

Use `service launchp stop` to stop the supervised interface. The service tracks
the launcher PID for status and signals the daemon supervisor for shutdown. It
can still be stopped and queried if its configuration later becomes invalid.

## Scope and integration

Project-owned launchp files live in this directory. The rc service and launcher
are installed from here by `libexec/rc/Makefile`. The existing `sbin/init`,
`/etc/rc`, `rc.subr`, getty, and terminal configuration remain at their
canonical upstream paths: they provide general operating-system boot and
login infrastructure and moving them would break inherited build/install
assumptions. They are not interface-specific components.

This service starts an installed interface executable; it does not provide a
window server, compositor, desktop shell, display driver, or login manager.
Those components must be implemented and installed separately before a
graphical session can be launched. Run the portable command-contract check
with `sh tests/launchp_test.sh` from this directory.

## Licensing

The launchp files are OpenLSD project additions. Existing FreeBSD-derived
startup sources retain their original notices and licensing terms.
