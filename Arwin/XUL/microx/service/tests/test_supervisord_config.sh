#!/bin/sh
set -eu

tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM
config="$tmpdir/invalid.conf"

# A malformed endpoint must be rejected before the supervisor starts a child.
printf '%s\n' 'broken not-a-number /tmp/microx-invalid.sock - - /bin/true' > "$config"
chmod 600 "$config"
if ./microx_supervisord -c "$config"; then
    echo "supervisor accepted an invalid service configuration" >&2
    exit 1
fi

# Non-canonical absolute socket paths must be rejected before any child starts.
printf '%s\\n' 'dotdot 47 /tmp/../tmp/microx-dotdot.sock - - /bin/true' > "$config"
chmod 600 "$config"
if ./microx_supervisord -c "$config"; then
    echo "supervisor accepted a socket path containing dot-dot" >&2
    exit 1
fi

# Embedded NUL bytes must not hide trailing configuration fields.
printf 'nul 43 /tmp/microx-nul.sock - - /bin/true\000 hidden\n' > "$config"
chmod 600 "$config"
if ./microx_supervisord -c "$config"; then
    echo "supervisor accepted an embedded NUL in configuration" >&2
    exit 1
fi

# Service names must be unique just like endpoint IDs and socket paths.
printf '%s\n' \
    'duplicate 44 /tmp/microx-duplicate-a.sock - - /bin/true' \
    'duplicate 45 /tmp/microx-duplicate-b.sock - - /bin/true' > "$config"
if ./microx_supervisord -c "$config"; then
    echo "supervisor accepted duplicate service names" >&2
    exit 1
fi

# Configuration paths must not follow symlinks.
printf '%s\n' 'target 46 /tmp/microx-target.sock - - /bin/true' > "$config"
chmod 600 "$config"
ln -s "$config" "$tmpdir/config-link"
if ./microx_supervisord -c "$tmpdir/config-link"; then
    echo "supervisor followed a symlinked configuration path" >&2
    exit 1
fi

# A configuration file writable by group/other must not be trusted.
chmod 666 "$config"
if ./microx_supervisord -c "$config"; then
    echo "supervisor accepted an unsafe configuration file mode" >&2
    exit 1
fi

# Valid configuration must launch the service and reap it on shutdown.
socket="$tmpdir/echo.sock"
valid="$tmpdir/valid.conf"
printf '%s\n' "echo 42 $socket - - $PWD/example_echo_service $socket 42 # trailing comment" > "$valid"
chmod 600 "$valid"
./microx_supervisord -c "$valid" &
supervisor=$!
ready=no
i=0
while [ "$i" -lt 100 ]; do
    if [ -S "$socket" ]; then
        ready=yes
        break
    fi
    i=$((i + 1))
    sleep 0.01
done
if [ "$ready" != yes ]; then
    kill -TERM "$supervisor" 2>/dev/null || true
    wait "$supervisor" || true
    echo "supervisor did not launch the configured service" >&2
    exit 1
fi
kill -TERM "$supervisor"
wait "$supervisor"
if [ -e "$socket" ]; then
    echo "supervisor shutdown left a stale service socket" >&2
    exit 1
fi

echo "microx supervisor configuration tests passed"
