#!/bin/sh
#
# Basic portable checks for the launchp command-line contract.

set -eu

LAUNCHP=$(dirname "$0")/../launchp

if sh "$LAUNCHP" invalid >/dev/null 2>&1; then
	echo "launchp accepted an invalid command" >&2
	exit 1
else
	status=$?
	[ "$status" -eq 64 ] || {
		echo "launchp returned $status for invalid command (expected 64)" >&2
		exit 1
	}
fi

if sh "$LAUNCHP" start >/dev/null 2>&1; then
	echo "launchp unexpectedly started without configuration" >&2
	exit 1
else
	status=$?
	case $status in
	77|78) ;;
	*)
		echo "launchp returned unexpected status $status without configuration" >&2
		exit 1
		;;
	esac
fi

echo "launchp command contract: ok"
