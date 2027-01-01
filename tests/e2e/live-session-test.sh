#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# Runs tst_LiveSessionReal against the backend that real-backend.sh started,
# in the E2E container on its network, and fails unless the frame-rate gate
# (16 mids of one session at 20 fps or more each) ran and passed.
#   tests/e2e/live-session-test.sh <build-dir>
# Needs the REEFRAME_E2E_NETWORK, _LIVE_BACKEND, _LIVE_LOGIN and
# _LIVE_CAMERA_ID lines that "real-backend.sh up" prints, in the environment.
set -euo pipefail

engine="${CONTAINER_ENGINE:-docker}"
if [ $# -ne 1 ]; then
    echo "usage: $0 <build-dir>" >&2
    exit 2
fi
for var in REEFRAME_E2E_NETWORK REEFRAME_E2E_LIVE_BACKEND REEFRAME_E2E_LIVE_LOGIN REEFRAME_E2E_LIVE_CAMERA_ID; do
    if [ -z "${!var:-}" ]; then
        echo "$var is not set; see real-backend.sh" >&2
        exit 2
    fi
done

here="$(cd "$(dirname "$0")" && pwd)"
source_dir="$(cd "$here/../.." && pwd)"
build_dir="$(realpath "$1")"
qt_dir="${QT_DIR:-}"
if [ -z "$qt_dir" ]; then
    qt_dir="$(sed -n 's/^Qt6_DIR:[A-Z]*=//p' "$build_dir/CMakeCache.txt" | head -1)"
    qt_dir="${qt_dir%/lib/cmake/Qt6}"
fi

image="${REEFRAME_E2E_IMAGE:-reeframe-fe-e2e:latest}"
"$engine" build -q -t "$image" "$here/container" >/dev/null

out="$(mktemp)"
trap 'rm -f "$out"' EXIT
status=0
"$engine" run --rm --network "$REEFRAME_E2E_NETWORK" \
    --user "$(id -u):$(id -g)" \
    -e HOME=/tmp -e QT_QPA_PLATFORM=offscreen \
    -e REEFRAME_LIVE_BACKEND="$REEFRAME_E2E_LIVE_BACKEND" \
    -e REEFRAME_LIVE_LOGIN="$REEFRAME_E2E_LIVE_LOGIN" \
    -e REEFRAME_LIVE_CAMERA="$REEFRAME_E2E_LIVE_CAMERA_ID" \
    -v "$source_dir:$source_dir:ro" \
    -v "$build_dir:$build_dir:ro" \
    -v "$qt_dir:$qt_dir:ro" \
    "$image" "$build_dir/tst_LiveSessionReal" 2>&1 | tee "$out" || status=$?
# A test that lacks its backend skips, which must not count as passing.
if ! grep -q "^PASS   : tst_LiveSessionReal::sixteenMidsKeepTheirFrameRate()" "$out"; then
    echo "the 16-mid frame-rate gate did not pass" >&2
    exit 1
fi
exit "$status"
