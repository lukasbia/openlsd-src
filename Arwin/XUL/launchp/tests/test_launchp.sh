#!/bin/sh
set -eu

LAUNCHP_DIR=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
TMP=$(mktemp -d)
DAEMON=
cleanup() {
    if [ -n "$DAEMON" ]; then
        kill "$DAEMON" 2>/dev/null || true
        wait "$DAEMON" 2>/dev/null || true
    fi
    rm -rf "$TMP"
}
trap cleanup EXIT HUP INT TERM

mkdir -m 700 "$TMP/runtime" "$TMP/Applications"
mkdir -m 755 "$TMP/Applications/Smoke.app"
mkdir -m 755 "$TMP/Applications/Smoke.app/bin"
cat > "$TMP/Applications/Smoke.app/launch.conf" <<'EOF'
Executable=bin/smoke
EOF
cat > "$TMP/smoke.c" <<'EOF'
#include <fcntl.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
int main(void) {
    const char *path = getenv("LAUNCHP_TEST_MARKER");
    int fd, status;
    pid_t child = fork();
    if (child < 0) return 4;
    if (child == 0) _exit(0);
    if (waitpid(child, &status, 0) != child || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0) return 5;
    if (path == NULL) return 2;
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return 3;
    (void)write(fd, "started", 7);
    close(fd);
    return 0;
}
EOF
${CC:-cc} -Wall -Wextra -Werror "$TMP/smoke.c" -o "$TMP/Applications/Smoke.app/bin/smoke"
chmod 755 "$TMP/Applications/Smoke.app/bin/smoke"

export LAUNCHP_TEST_MARKER="$TMP/started"
"$LAUNCHP_DIR/launchp" -s "$TMP/runtime/launchp.sock" -d "$TMP/Applications" &
DAEMON=$!
i=0
while [ ! -S "$TMP/runtime/launchp.sock" ]; do
    i=$((i + 1))
    [ "$i" -lt 100 ] || { echo "launchp socket did not appear" >&2; exit 1; }
    sleep 0.05
done

LAUNCHP_TEST_MARKER="$TMP/started" XDG_RUNTIME_DIR="$TMP/runtime" \
    "$LAUNCHP_DIR/launchpctl" open Smoke >/dev/null
i=0
while [ ! -f "$TMP/started" ]; do
    i=$((i + 1))
    [ "$i" -lt 100 ] || { echo "application was not executed" >&2; exit 1; }
    sleep 0.05
done

# Binary NUL bytes must not truncate the manifest and hide trailing data.
rm -f "$TMP/started"
printf 'Executable=bin/smoke\0Executable=bin/smoke\n' > "$TMP/Applications/Smoke.app/launch.conf"
if XDG_RUNTIME_DIR="$TMP/runtime" "$LAUNCHP_DIR/launchpctl" open Smoke >/dev/null 2>&1; then
    echo "NUL-containing manifest unexpectedly accepted" >&2
    exit 1
fi
[ ! -e "$TMP/started" ] || { echo "NUL manifest launched application" >&2; exit 1; }

# Only a terminal CR (CRLF) is valid; an embedded CR cannot hide a suffix.
printf 'Executable=bin/smoke\rhidden\n' > "$TMP/Applications/Smoke.app/launch.conf"
if XDG_RUNTIME_DIR="$TMP/runtime" "$LAUNCHP_DIR/launchpctl" open Smoke >/dev/null 2>&1; then
    echo "malformed CR manifest unexpectedly accepted" >&2
    exit 1
fi
[ ! -e "$TMP/started" ] || { echo "malformed CR manifest launched application" >&2; exit 1; }

# A well-formed CRLF manifest remains supported.
printf 'Executable=bin/smoke\r\n' > "$TMP/Applications/Smoke.app/launch.conf"
XDG_RUNTIME_DIR="$TMP/runtime" "$LAUNCHP_DIR/launchpctl" open Smoke >/dev/null
i=0
while [ ! -f "$TMP/started" ]; do
    i=$((i + 1))
    [ "$i" -lt 100 ] || { echo "CRLF manifest application was not executed" >&2; exit 1; }
    sleep 0.05
done

# Never honor set-user-ID or set-group-ID bits from an application bundle.
rm -f "$TMP/started"
chmod 4755 "$TMP/Applications/Smoke.app/bin/smoke"
if XDG_RUNTIME_DIR="$TMP/runtime" "$LAUNCHP_DIR/launchpctl" open Smoke >/dev/null 2>&1; then
    echo "set-ID application unexpectedly launched" >&2
    exit 1
fi
[ ! -e "$TMP/started" ] || { echo "set-ID application was executed" >&2; exit 1; }
chmod 755 "$TMP/Applications/Smoke.app/bin/smoke"

if XDG_RUNTIME_DIR="$TMP/runtime" "$LAUNCHP_DIR/launchpctl" open Missing >/dev/null 2>&1; then
    echo "missing application unexpectedly launched" >&2
    exit 1
fi

# A full-size reply buffer verifies the daemon returns an IPC error frame,
# not a successful reply containing an uninitialized payload.
cat > "$TMP/error_probe.c" <<'EOF'
#include "microx_service.h"
#include "launchp_protocol.h"
#include <errno.h>
#include <string.h>
int main(int argc, char **argv) {
    struct launchp_request request;
    unsigned char reply[MICROX_IPC_MAX_PAYLOAD];
    size_t reply_size = sizeof(reply);
    if (argc != 2) return 2;
    memset(&request, 0, sizeof(request));
    strcpy(request.app_id, "Missing");
    if (microx_call(argv[1], LAUNCHP_ENDPOINT, &request, sizeof(request),
        reply, &reply_size, 5000) == 0) return 1;
    return errno == ENOENT ? 0 : 3;
}
EOF
${CC:-cc} -Wall -Wextra -Werror -I"$LAUNCHP_DIR/../microx/service" \
    -I"$LAUNCHP_DIR" "$TMP/error_probe.c" \
    "$LAUNCHP_DIR/../microx/service/microx_service.c" -o "$TMP/error_probe"
"$TMP/error_probe" "$TMP/runtime/launchp.sock"
echo "launchp disk application smoke test: PASS"
