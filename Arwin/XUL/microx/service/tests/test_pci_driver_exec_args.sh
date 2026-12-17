#!/bin/sh
set -eu

launcher=${1:-./iobus_pci_driver_exec}

expect_usage_error()
{
    set +e
    "$launcher" "$@" >/dev/null 2>&1
    status=$?
    set -e
    if [ "$status" -ne 64 ]; then
        echo "expected usage error (64), got $status for: $*" >&2
        exit 1
    fi
}

expect_usage_error
expect_usage_error 0 1101 0 2 0 0 1 /usr/local/libexec/driver
expect_usage_error 1101 0 0 2 0 0 1 /usr/local/libexec/driver
expect_usage_error 1101 1101 0 2 32 0 1 /usr/local/libexec/driver
expect_usage_error 1101 1101 0 2 0 8 1 /usr/local/libexec/driver
expect_usage_error 1101 1101 0 2 0 0 0 /usr/local/libexec/driver
expect_usage_error 1101 1101 0 2 0 0 64 /usr/local/libexec/driver
expect_usage_error 1101 1101 0 2 0 0 1 relative-driver

echo "PCI driver launcher argument tests passed"
