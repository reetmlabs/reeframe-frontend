# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

import re
from pathlib import Path

from reeframe_e2e.atspi import press_key, press_keys
from test_live_view import put_on_matrix

REPO = Path(__file__).resolve().parents[2]


def app_version():
    cmake = (REPO / "CMakeLists.txt").read_text()
    return re.search(r"project\(ReeframeFrontend\s+VERSION (\S+)", cmake).group(1)


def open_section(app, title):
    app.button("Settings").click()
    app.find("push button", title, within=app.find("dialog", "Settings")).click()


def test_hiding_the_tile_close_button_applies_at_once_and_survives_a_restart(signed_in):
    app = signed_in
    tile = put_on_matrix(app, "Front Door")
    # A tile's actions show while the pointer is over it.
    tile.hover()
    app.button("Close", within=tile)

    open_section(app, "Live view")
    toggle = app.find("check box", "Close button on tiles")
    assert toggle.checked
    toggle.click()
    press_key("Escape")
    app.wait_gone("dialog", "Settings")
    tile = app.find("panel", "Front Door", within=app.find("panel", "Camera matrix"))
    tile.hover()
    app.button("Enlarge", within=tile)
    assert not app.exists("push button", "Close", within=tile)

    app = app.session.relaunch()
    tile = app.find("panel", "Front Door", within=app.find("panel", "Camera matrix"), timeout=15)
    tile.hover()
    app.button("Enlarge", within=tile)
    assert not app.exists("push button", "Close", within=tile)
    open_section(app, "Live view")
    assert not app.find("check box", "Close button on tiles").checked


def test_finding_a_setting_across_sections(signed_in):
    app = signed_in
    press_keys("ctrl+,")
    app.field("Find a setting").type("jump")
    app.find("heading", 'Settings matching "jump"')
    app.find("list item", "Jump step")
    app.find("list item", "Jump back")


def test_about_shows_the_app_and_backend_versions(signed_in):
    app = signed_in
    open_section(app, "About")
    app.find("image", "Reeframe", within=app.find("dialog", "Settings"))
    app.find("label", f"Reeframe: Version {app_version()}")
    app.find("label", "E2E Site server: Version 0.4.0-e2e")
