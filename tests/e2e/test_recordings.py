# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

import datetime

from reeframe_e2e.atspi import press_key
from test_cameras import camera_row


def open_recordings_of(app, camera):
    """Selects the camera; its recordings show in the inspector, which is
    open unless someone closed it."""
    camera_row(app, camera).click()
    if not app.exists("list", "Recording days"):
        app.button("Inspector").click()
    return app.find("list", "Recording days")


def today_label():
    return datetime.date.today().strftime("%a, %-d %b %Y")


def test_the_recordings_panel_lists_todays_coverage(signed_in):
    app = signed_in
    days = open_recordings_of(app, "Front Door")
    today = app.find("list item", today_label(), within=days)
    assert today.description == "20m recorded"


def test_exporting_a_day_saves_the_file_the_backend_made(signed_in, backend, tmp_path):
    app = signed_in
    days = open_recordings_of(app, "Front Door")
    today = app.find("list item", today_label(), within=days)
    app.button("Export day", within=today).click()

    app.button("Save…", within=today, timeout=15).click()
    target = tmp_path / "front-door.mp4"
    dialog = app.find("dialog", "Save Export")
    app.field("File name:", within=dialog).type(str(target))
    press_key("Return")

    app.find("label", f"Saved to {target}", timeout=10)
    assert target.read_text() == "fake mp4 export data\n"
    request = backend.requests("POST", "/recordings/export")[-1]["body"]
    assert request["camera_id"] == "cam-front"
