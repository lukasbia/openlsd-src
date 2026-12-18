#!/bin/sh
#
# Portable command-contract and argument-forwarding checks.

set -eu

LAUNCHP=$(dirname "$0")/../launchp
TMPDIR_BASE=${TMPDIR:-/tmp}
TESTDIR=$(mktemp -d "$TMPDIR_BASE/launchp-test.XXXXXX")
trap 'rm -rf "$TESTDIR"' EXIT HUP INT TERM

fail()
{
	echo "launchp test: $*" >&2
	exit 1
}

if sh "$LAUNCHP" invalid >/dev/null 2>&1; then
	fail "accepted an invalid command"
else
	status=$?
	[ "$status" -eq 64 ] || fail "invalid command returned $status, expected 64"
fi

if [ "$(id -u)" -eq 0 ]; then
	if launchp_command=/bin/true sh "$LAUNCHP" start >/dev/null 2>&1; then
		fail "root was allowed to start the interface"
	else
		status=$?
		[ "$status" -eq 77 ] || fail "root refusal returned $status, expected 77"
	fi
	echo "launchp command contract: ok (root checks)"
	exit 0
fi

for bad_command in relative/path "$TESTDIR/missing"; do
	if launchp_command="$bad_command" sh "$LAUNCHP" start >/dev/null 2>&1; then
		fail "accepted invalid executable path: $bad_command"
	else
		status=$?
		[ "$status" -eq 78 ] || fail "invalid path returned $status, expected 78"
	fi
done

cat > "$TESTDIR/not-executable" <<'TARGET'
#!/bin/sh
exit 0
TARGET
if launchp_command="$TESTDIR/not-executable" sh "$LAUNCHP" start >/dev/null 2>&1; then
	fail "accepted a non-executable interface"
else
	status=$?
	[ "$status" -eq 78 ] || fail "non-executable returned $status, expected 78"
fi

cat > "$TESTDIR/target" <<'TARGET'
#!/bin/sh
printf '%s\n' "$@" > "$LAUNCHP_TEST_OUTPUT"
TARGET
chmod 755 "$TESTDIR/target"

LAUNCHP_TEST_OUTPUT="$TESTDIR/output" \
launchp_command="$TESTDIR/target" \
launchp_args='--display :0 --safe-mode' \
export LAUNCHP_TEST_OUTPUT launchp_command launchp_args

sh "$LAUNCHP" start
printf '%s\n' '--display' ':0' '--safe-mode' > "$TESTDIR/expected"
cmp "$TESTDIR/expected" "$TESTDIR/output" || fail "arguments were not forwarded intact"

echo "launchp command contract: ok"
