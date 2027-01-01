# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""A camera of a real backend plays over WebRTC, on a tile and in the full
view. Skipped unless REEFRAME_E2E_LIVE_BACKEND names the backend
(https://host:port), REEFRAME_E2E_LIVE_LOGIN its user as name:password and
REEFRAME_E2E_LIVE_CAMERA a camera's name."""

import os
import time

import pytest

from test_live_view import put_on_matrix

BACKEND = os.environ.get("REEFRAME_E2E_LIVE_BACKEND", "")
LOGIN = os.environ.get("REEFRAME_E2E_LIVE_LOGIN", "")
CAMERA = os.environ.get("REEFRAME_E2E_LIVE_CAMERA", "")

pytestmark = pytest.mark.skipif(not (BACKEND and LOGIN and CAMERA),
                                reason="set REEFRAME_E2E_LIVE_BACKEND, _LOGIN and _CAMERA")

FELL_BACK = "so this camera plays over RTSP"


@pytest.fixture
def live_log(monkeypatch):
    """Makes the app log its live sessions, read back with log()."""
    monkeypatch.setenv("QT_LOGGING_RULES", os.environ.get("REEFRAME_E2E_LOG_RULES", "reeframe.liveview.debug=true"))


def log(app):
    with open(app.session.process.log_path, encoding="utf-8", errors="replace") as f:
        return f.read()


def sign_in_to_backend(app):
    app.field("Server address").type(BACKEND)
    app.button("Continue").click()
    app.button("Trust this server").click()
    name, password = LOGIN.split(":", 1)
    app.field("Username").type(name)
    app.password_field().type(password)
    app.button("Continue").click()
    # The backend has its cameras already.
    app.find("heading", "Add your cameras", timeout=15)
    app.button("Skip").click()
    app.button("Open Live").click()


STATES = ("Connecting…", "Reconnecting", "No live view", "Loading…")


def plays(app, panel):
    """Waits until panel shows video: no state over it and no fallback note."""
    app.wait_until(lambda: not any(app.exists("label", state, within=panel) for state in STATES),
                   timeout=20, message="video plays")
    # WebRTC gets three seconds to connect before the restream takes over.
    time.sleep(4)
    assert not any(app.exists("label", state, within=panel) for state in STATES)
    assert not app.exists("label", FELL_BACK, contains=True, within=panel)


def test_a_camera_plays_over_webrtc_on_a_tile_and_on_main_in_the_full_view(live_log, app):
    sign_in_to_backend(app)
    tile = put_on_matrix(app, CAMERA)
    plays(app, tile)
    app.wait_until(lambda: "live session /live/sessions/" in log(app),
                   message="the backend answered a live session")
    assert '"sub" on mid' in log(app).split("live session start", 1)[1].splitlines()[0]

    # The full view plays main on a line of the same session, which the
    # backend switches to at main's next keyframe.
    tile.double_click()
    app.find("heading", CAMERA)
    app.wait_until(lambda: "live session plays main for main" in log(app),
                   timeout=15, message="the backend switched to main")
    assert not app.exists("label", FELL_BACK, contains=True)
