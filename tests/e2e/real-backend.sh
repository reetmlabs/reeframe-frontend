#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# Starts a real backend with a test camera in containers, for the tests that
# need one (test_live_real_backend.py, test_installed_app.py, the real tests
# of test_live_sessions.py, and live-session-test.sh).
#   tests/e2e/real-backend.sh up [backend tag]   start, print the test variables
#   tests/e2e/real-backend.sh logs               print the containers' logs
#   tests/e2e/real-backend.sh down               remove everything it started
# "up" prints REEFRAME_E2E_* lines (name=value) for run-in-container.sh and
# live-session-test.sh.
# REEFRAME_E2E_STACK names the containers, network and volume (default
# reeframe-e2e), REEFRAME_E2E_BACKEND_PORT the backend's port on 127.0.0.1.
set -euo pipefail

engine="${CONTAINER_ENGINE:-docker}"
stack="${REEFRAME_E2E_STACK:-reeframe-e2e}"
port="${REEFRAME_E2E_BACKEND_PORT:-18090}"
network="$stack-net"
camera="$stack-camera"
backend="$stack-backend"
volume="$stack-data"
camera_image="bluenviron/mediamtx:1.23.0-ffmpeg"
camera_name="Test-pattern"

log() { echo "$@" >&2; }

# ffmpeg inside the camera container publishes a test pattern on rtsp://camera:8554/<path>;
# path names have no underscore, which mediamtx reads as a separator.
pattern() {
    echo "ffmpeg -nostdin -loglevel error -re -f lavfi -i testsrc2=size=$1:rate=25" \
         "-c:v libx264 -preset ultrafast -tune zerolatency -g 25 -profile:v baseline" \
         "-pix_fmt yuv420p -f rtsp rtsp://localhost:8554/$2"
}

api() {
    local method="$1" path="$2" token="$3" body="${4:-}"
    curl -skf -X "$method" "https://127.0.0.1:$port$path" \
        -H "content-type: application/json" \
        ${token:+-H "authorization: Bearer $token"} \
        ${body:+-d "$body"}
}

json() { python3 -c "import json, sys; print(json.load(sys.stdin)$1)"; }

up() {
    local tag="${1:-0.4.4}"
    if [[ ! "$tag" =~ ^[A-Za-z0-9][A-Za-z0-9._-]*$ ]]; then
        log "not an image tag: $tag"
        exit 2
    fi
    local image="ghcr.io/reetmlabs/reeframe-backend:$tag"
    "$engine" network create "$network" >/dev/null
    "$engine" run -d --name "$camera" --network "$network" \
        -e MTX_PATHS_MAIN_RUNONINIT="$(pattern 1280x720 main)" \
        -e MTX_PATHS_MAIN_RUNONINITRESTART=yes \
        -e MTX_PATHS_SUB_RUNONINIT="$(pattern 640x360 sub)" \
        -e MTX_PATHS_SUB_RUNONINITRESTART=yes \
        "$camera_image" >/dev/null
    "$engine" run -d --name "$backend" --network "$network" \
        -e VMS_ENCRYPTION_KEY="$(openssl rand -base64 32)" \
        -e VMS_AUTH__JWT_SECRET="$(openssl rand -base64 32)" \
        -p "127.0.0.1:$port:8080" -v "$volume:/var/lib/reeframe" \
        "$image" >/dev/null
    log "waiting for $image"
    for _ in $(seq 60); do
        api GET /health "" >/dev/null 2>&1 && break
        sleep 1
    done
    api GET /health "" >/dev/null

    local password token
    password="$(openssl rand -hex 12)"
    [ -n "${GITHUB_ACTIONS:-}" ] && echo "::add-mask::$password" >&2
    local setup_token
    setup_token="$("$engine" exec "$backend" cat /var/lib/reeframe/setup-token)"
    api POST /auth/setup "" \
        "{\"username\":\"admin\",\"password\":\"$password\",\"setup_token\":\"$setup_token\"}" >/dev/null
    token="$(api POST /auth/login "" "{\"username\":\"admin\",\"password\":\"$password\"}" | json '["access_token"]')"
    local camera_id
    camera_id="$(api POST /cameras "$token" \
        "{\"name\":\"$camera_name\",\"rtsp_url\":\"rtsp://$camera:8554/main\",\"sub_rtsp_url\":\"rtsp://$camera:8554/sub\"}" |
        json '["id"]')"
    log "backend $tag runs with camera $camera_name"

    echo "REEFRAME_E2E_NETWORK=$network"
    echo "REEFRAME_E2E_LIVE_BACKEND=https://$backend:8080"
    echo "REEFRAME_E2E_LIVE_LOGIN=admin:$password"
    echo "REEFRAME_E2E_LIVE_CAMERA=$camera_name"
    echo "REEFRAME_E2E_LIVE_CAMERA_ID=$camera_id"
}

logs() {
    for name in "$backend" "$camera"; do
        echo "== $name"
        "$engine" logs "$name" 2>&1 || true
    done
}

down() {
    "$engine" rm -f "$backend" "$camera" >/dev/null 2>&1 || true
    "$engine" network rm "$network" >/dev/null 2>&1 || true
    "$engine" volume rm "$volume" >/dev/null 2>&1 || true
}

case "${1:-}" in
    up) shift; up "$@" ;;
    logs) logs ;;
    down) down ;;
    *) echo "usage: $0 up [backend tag] | logs | down" >&2; exit 2 ;;
esac
