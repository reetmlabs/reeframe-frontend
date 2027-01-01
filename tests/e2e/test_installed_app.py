# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""The app as the Linux installer sets it up: install.sh writes
/etc/reeframe/frontend-defaults.json with "This computer" as the only site, so
the app opens on that server's certificate check. Runs against a real backend
and is skipped unless REEFRAME_E2E_LIVE_BACKEND, _LOGIN and _CAMERA name one,
like test_live_real_backend.py."""

import json
import time

import pytest

from test_live_real_backend import (BACKEND, CAMERA, FELL_BACK, LOGIN, live_log,  # noqa: F401
                                    log, plays, pytestmark)
from test_live_view import put_on_matrix
from test_secure_first_run import fingerprint_of


@pytest.fixture
def installed(tmp_path, monkeypatch):
    """The defaults file install.sh writes, with the backend as "This computer"."""
    defaults = tmp_path / "frontend-defaults.json"
    defaults.write_text(json.dumps({"sites": [{"name": "This computer", "url": BACKEND}]}))
    monkeypatch.setenv("REEFRAME_FRONTEND_DEFAULTS", str(defaults))


def test_an_installed_app_trusts_its_server_signs_in_and_plays_over_webrtc(
        installed, live_log, app):  # noqa: F811
    # No first-run steps and no address to type: the site is there, and its
    # certificate comes first, in the main window.
    app.find("heading", "Check the server's certificate", timeout=30)
    assert not app.exists("heading", "Connect to your Reeframe server")
    app.find(None, "Fingerprint " + fingerprint_of(BACKEND))
    app.button("Trust this server").click()

    app.find("heading", "Sign in to This computer", timeout=15)
    name, password = LOGIN.split(":", 1)
    app.field("Username").type(name)
    app.password_field().type(password)
    app.button("Connect").click()
    # Signed in, the app is on Live.
    app.wait_gone("password text", timeout=15)
    app.find("heading", "Live")

    tile = put_on_matrix(app, CAMERA)
    plays(app, tile)
    app.wait_until(lambda: "live session /live/sessions/" in log(app),
                   message="the backend answered a live session")

    # The full view plays main over WebRTC too.
    tile.double_click()
    app.find("heading", CAMERA)
    app.wait_until(lambda: "live session plays main for main" in log(app),
                   timeout=15, message="the backend switched to main")
    # WebRTC gets three seconds to connect before the restream takes over.
    time.sleep(4)
    assert not app.exists("label", FELL_BACK, contains=True)
    assert FELL_BACK not in log(app)
