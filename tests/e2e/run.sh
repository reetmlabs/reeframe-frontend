#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# Runs the end-to-end tests on a virtual X display with its own D-Bus session
# and accessibility bus.
#   tests/e2e/run.sh <build-dir> [pytest arguments]
set -euo pipefail

if [ $# -lt 1 ]; then
    echo "usage: $0 <build-dir> [pytest arguments]" >&2
    exit 2
fi

if [ -z "${REEFRAME_E2E_SESSION:-}" ]; then
    exec env REEFRAME_E2E_SESSION=1 dbus-run-session -- "$0" "$@"
fi

export REEFRAME_BUILD_DIR="$(realpath "$1")"
shift
here="$(cd "$(dirname "$0")" && pwd)"

export XDG_RUNTIME_DIR="$(mktemp -d)"
chmod 700 "$XDG_RUNTIME_DIR"

display=":${REEFRAME_E2E_DISPLAY:-97}"
Xvfb "$display" -screen 0 1600x1000x24 -nolisten tcp >"$XDG_RUNTIME_DIR/xvfb.log" 2>&1 &
xvfb_pid=$!
export DISPLAY="$display"
for _ in $(seq 50); do
    [ -e "/tmp/.X11-unix/X${display#:}" ] && break
    sleep 0.1
done

atspi_launcher="$(command -v at-spi-bus-launcher || echo /usr/libexec/at-spi-bus-launcher)"
"$atspi_launcher" --launch-immediately >"$XDG_RUNTIME_DIR/atspi.log" 2>&1 &
atspi_pid=$!

cleanup() {
    kill "$atspi_pid" "$xvfb_pid" 2>/dev/null || true
}
trap cleanup EXIT

cd "$here"
"${PYTHON:-python3}" -m pytest -p no:cacheprovider "$@"
