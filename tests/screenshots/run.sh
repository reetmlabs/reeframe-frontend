#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# Runs the screenshot comparison on a virtual X display with Mesa's software
# OpenGL, so the screens render the same with or without a GPU.
#   tests/screenshots/run.sh <build-dir>           compare with the baselines
#   tests/screenshots/run.sh <build-dir> --update  write new baselines
set -euo pipefail

if [ $# -lt 1 ]; then
    echo "usage: $0 <build-dir> [--update] [test arguments]" >&2
    exit 2
fi
build="$(realpath "$1")"
shift
if [ "${1:-}" = "--update" ]; then
    export REEFRAME_UPDATE_SCREENSHOTS=1
    shift
fi

display=":${REEFRAME_SCREENSHOT_DISPLAY:-96}"
Xvfb "$display" -screen 0 1600x1000x24 -nolisten tcp >/dev/null 2>&1 &
xvfb_pid=$!
trap 'kill "$xvfb_pid" 2>/dev/null || true' EXIT
for _ in $(seq 50); do
    [ -e "/tmp/.X11-unix/X${display#:}" ] && break
    sleep 0.1
done

DISPLAY="$display" QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 \
    "$build/reeframe-fe-screenshots" "$@"
