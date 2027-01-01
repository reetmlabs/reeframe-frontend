#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# Runs the end-to-end tests inside a clean container, so they do not depend on
# the desktop session of the machine they run on.
#   tests/e2e/run-in-container.sh <build-dir> [pytest arguments]
# Needs docker or podman. QT_DIR points at the Qt the build used; it is
# mounted read only at the same path, like the source tree and the build.
set -euo pipefail

if [ $# -lt 1 ]; then
    echo "usage: $0 <build-dir> [pytest arguments]" >&2
    exit 2
fi

engine="${CONTAINER_ENGINE:-$(command -v podman || command -v docker || true)}"
if [ -z "$engine" ]; then
    echo "needs docker or podman" >&2
    exit 2
fi

here="$(cd "$(dirname "$0")" && pwd)"
source_dir="$(cd "$here/../.." && pwd)"
build_dir="$(realpath "$1")"
shift

qt_dir="${QT_DIR:-}"
if [ -z "$qt_dir" ]; then
    qt_dir="$(sed -n 's/^Qt6_DIR:[A-Z]*=//p' "$build_dir/CMakeCache.txt" | head -1)"
    qt_dir="${qt_dir%/lib/cmake/Qt6}"
fi
if [ ! -d "$qt_dir/lib" ]; then
    echo "set QT_DIR to the Qt the build used" >&2
    exit 2
fi

image="${REEFRAME_E2E_IMAGE:-reeframe-fe-e2e:latest}"
"$engine" build -q -t "$image" "$here/container" >/dev/null

artifacts=()
if [ -n "${REEFRAME_E2E_ARTIFACTS:-}" ]; then
    mkdir -p "$REEFRAME_E2E_ARTIFACTS"
    artifacts=(-v "$(realpath "$REEFRAME_E2E_ARTIFACTS"):/artifacts"
               -e REEFRAME_E2E_ARTIFACTS=/artifacts)
fi

# REEFRAME_E2E_NETWORK joins a container network, e.g. one with a real
# backend; REEFRAME_E2E_LIVE_* name it for test_live_real_backend.py, and
# REEFRAME_E2E_LOG_RULES sets the logging rules of those tests.
network=()
[ -n "${REEFRAME_E2E_NETWORK:-}" ] && network=(--network "$REEFRAME_E2E_NETWORK")
live=()
for var in REEFRAME_E2E_LIVE_BACKEND REEFRAME_E2E_LIVE_LOGIN REEFRAME_E2E_LIVE_CAMERA REEFRAME_E2E_LOG_RULES; do
    [ -n "${!var:-}" ] && live+=(-e "$var")
done

tty=()
[ -t 1 ] && tty=(-t)

exec "$engine" run --rm -i "${tty[@]}" \
    --user "$(id -u):$(id -g)" \
    -e HOME=/tmp -e PYTHONDONTWRITEBYTECODE=1 \
    -v "$source_dir:$source_dir:ro" \
    -v "$build_dir:$build_dir:ro" \
    -v "$qt_dir:$qt_dir:ro" \
    "${artifacts[@]}" \
    "${network[@]}" \
    "${live[@]}" \
    -w "$source_dir" \
    "$image" \
    tests/e2e/run.sh "$build_dir" "$@"
