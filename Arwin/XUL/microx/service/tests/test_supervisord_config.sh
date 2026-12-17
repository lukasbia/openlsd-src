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

# A configuration file writable by group/other must not be trusted.
chmod 666 "$config"
if ./microx_supervisord -c "$config"; then
    echo "supervisor accepted an unsafe configuration file mode" >&2
    exit 1
fi

echo "microx supervisor configuration tests passed"
