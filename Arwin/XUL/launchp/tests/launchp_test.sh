#!/bin/sh
#
# Portable command-contract and argument-forwarding checks.

set -eu

LAUNCHP=$(dirname "$0")/../launchp
TMPDIR_BASE=${TMPDIR:-/tmp}
TESTDIR=$(mktemp -d "$TMPDIR_BASE/launchp-test.XXXXXX")
trap 'rm -rf "$TESTDIR"' EXIT

fail()
{
	echo "launchp test: $*" >&2
	exit 1
}

if grep -Eq '^[[:space:]]*launchp_enable=' "$(dirname "$0")/../launchp.conf.sample"; then
	fail "sample config must not override the rc.conf enable flag"
fi
RC_SERVICE=$(dirname "$LAUNCHP")/rc.d/launchp
grep -F '__launchp_rc_enable=$launchp_enable' "$RC_SERVICE" >/dev/null || fail "rc service does not preserve the rc.conf enable flag"
grep -F 'launchp_enable=$__launchp_rc_enable' "$RC_SERVICE" >/dev/null || fail "launchp config can override the rc.conf enable flag"
grep -F 'unset launchp_env launchp_user' "$RC_SERVICE" >/dev/null || fail "rc.subr command-user hook is not cleared"
grep -F 'unset __launchp_rc_enable launchp_user' "$RC_SERVICE" >/dev/null || fail "config can restore the rc.subr command-user hook"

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
printf '%s\n' "${DISPLAY-}" "${XDG_RUNTIME_DIR-}" > "$LAUNCHP_TEST_ENV_OUTPUT"
printf '%s\n' "${launchp_command-unset}" "${launchp_args-unset}" "${launchp_environment-unset}" "${launchp_env-unset}" "${__launchp_ifs-unset}" "${__launchp_status-unset}" "${__launchp_exec_command-unset}" "${launchp_session_user-unset}" "${launchp_user-unset}" "${launchp_config-unset}" "${launchp_enable-unset}" > "$LAUNCHP_TEST_INTERNAL_OUTPUT"
TARGET
chmod 755 "$TESTDIR/target"

LAUNCHP_TEST_OUTPUT="$TESTDIR/output" \
LAUNCHP_TEST_ENV_OUTPUT="$TESTDIR/env-output" \
LAUNCHP_TEST_INTERNAL_OUTPUT="$TESTDIR/internal-output" \
launchp_command="$TESTDIR/target" \
launchp_args='--display :0 --safe-mode $(id) *.txt' \
launchp_environment='DISPLAY=:0 XDG_RUNTIME_DIR=/tmp/launchp-session' \
launchp_env='SHOULD_NOT_LEAK=1' \
__launchp_exec_command='/tmp/should-not-leak' \
launchp_session_user='should-not-leak' \
launchp_user='should-not-leak' \
launchp_config='/tmp/should-not-leak' \
launchp_enable='YES' \
export LAUNCHP_TEST_OUTPUT LAUNCHP_TEST_ENV_OUTPUT LAUNCHP_TEST_INTERNAL_OUTPUT launchp_command launchp_args launchp_environment launchp_env __launchp_exec_command launchp_session_user launchp_user launchp_config launchp_enable

sh "$LAUNCHP" start
printf '%s\n' '--display' ':0' '--safe-mode' '$(id)' '*.txt' > "$TESTDIR/expected"
cmp "$TESTDIR/expected" "$TESTDIR/output" || fail "arguments were not forwarded intact"
printf '%s\n' ":0" "/tmp/launchp-session" > "$TESTDIR/expected-env"
cmp "$TESTDIR/expected-env" "$TESTDIR/env-output" || fail "session environment was not applied"
printf '%s\n' unset unset unset unset unset unset unset unset unset unset unset > "$TESTDIR/expected-internal"
cmp "$TESTDIR/expected-internal" "$TESTDIR/internal-output" || fail "launcher settings leaked into interface environment"

# Environment values are exported literally; command substitutions are not evaluated.
launchp_environment='DISPLAY=$(id)' sh "$LAUNCHP" start
grep -F '$(id)' "$TESTDIR/env-output" >/dev/null || fail "environment value was evaluated as shell code"

for invalid_env in '1BAD=value' 'launchp_command=/bin/true' '__launchp_ifs=changed' 'HOME=/tmp/override'; do
	if launchp_environment="$invalid_env" launchp_command="$TESTDIR/target" sh "$LAUNCHP" start >/dev/null 2>&1; then
		fail "accepted invalid or reserved environment assignment: $invalid_env"
	else
		status=$?
		[ "$status" -eq 78 ] || fail "invalid environment returned $status, expected 78"
	fi
done

echo "launchp command contract: ok"
