# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

import re
from pathlib import Path

from reeframe_e2e.atspi import press_key
from test_live_view import put_on_matrix

REPO = Path(__file__).resolve().parents[2]


def app_version():
    cmake = (REPO / "CMakeLists.txt").read_text()
    return re.search(r"project\(ReeframeFrontend\s+VERSION (\S+)", cmake).group(1)


def test_hiding_the_tile_close_button_applies_and_survives_a_restart(signed_in):
    app = signed_in
    tile = put_on_matrix(app, "Front Door")
    # A tile's actions show while the pointer is over it.
    tile.hover()
    app.button("Close", within=tile)

    app.button("Settings").click()
    toggle = app.find("check box", "Show close button")
    assert toggle.checked
    toggle.click()
    app.button("Apply").click()
    press_key("Escape")
    app.wait_gone("check box", "Show close button")
    tile = app.find("panel", "Front Door", within=app.find("panel", "Camera matrix"))
    tile.hover()
    app.button("Enlarge", within=tile)
    assert not app.exists("push button", "Close", within=tile)

    app = app.session.relaunch()
    tile = app.find("panel", "Front Door", within=app.find("panel", "Camera matrix"), timeout=15)
    tile.hover()
    app.button("Enlarge", within=tile)
    assert not app.exists("push button", "Close", within=tile)
    app.button("Settings").click()
    assert not app.find("check box", "Show close button").checked


def test_cancel_discards_changed_settings(signed_in):
    app = signed_in
    app.button("Settings").click()
    app.find("check box", "Show enlarge button").click()
    app.button("Cancel").click()
    assert app.find("check box", "Show enlarge button").checked


def test_about_shows_the_app_and_backend_versions(signed_in):
    app = signed_in
    app.button("Settings").click()
    app.find("page tab", "About").click()
    assert app.find("label", "Version").description == app_version()
    assert app.find("label", "E2E Site").description == "0.4.0-e2e"
