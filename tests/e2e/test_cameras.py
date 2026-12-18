# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

import time

CAMERAS = "Cameras"


def camera_row(app, name, **kwargs):
    return app.find("list item", name, within=app.find("list", CAMERAS), **kwargs)


def test_the_camera_list_shows_the_backends_cameras(signed_in):
    app = signed_in
    assert camera_row(app, "Front Door").description == "Recording"
    assert camera_row(app, "Back Yard").description == ""


def test_adding_a_camera_saves_it_and_lists_it(signed_in, backend):
    app = signed_in
    app.button("Add Camera").click()
    dialog = app.find("dialog")
    app.field("Name", within=dialog).type("Garage")
    app.field("Location", within=dialog).type("Driveway")
    app.field("RTSP URL (main stream)", within=dialog).type("rtsp://10.0.0.30:554/main")
    app.button("Add", within=dialog).click()
    app.wait_gone("dialog")

    camera_row(app, "Garage")
    created = backend.requests("POST", "/cameras")[-1]["body"]
    assert created["name"] == "Garage"
    assert created["location"] == "Driveway"
    assert created["rtsp_url"] == "rtsp://10.0.0.30:554/main"


def test_editing_a_camera_saves_the_new_name(signed_in, backend):
    app = signed_in
    row = camera_row(app, "Back Yard").hover()
    app.button("Edit", within=row).click()
    dialog = app.find("dialog")
    name = app.field("Name", within=dialog)
    assert name.text == "Back Yard"
    name.type("Back Garden")
    app.button("Save", within=dialog).click()
    app.wait_gone("dialog")

    camera_row(app, "Back Garden")
    patch = backend.requests("PATCH", "/cameras/cam-yard")[-1]["body"]
    assert patch["name"] == "Back Garden"


def test_deleting_a_camera_can_be_undone_then_goes_through(signed_in, backend):
    app = signed_in
    row = camera_row(app, "Back Yard").hover()
    app.button("Delete", within=row).click()
    app.button("Delete", within=app.find("dialog")).click()
    app.wait_gone("list item", "Back Yard")

    app.button("Undo").click()
    camera_row(app, "Back Yard")
    time.sleep(6)
    assert backend.requests("DELETE", "/cameras/cam-yard") == []

    row = camera_row(app, "Back Yard").hover()
    app.button("Delete", within=row).click()
    app.button("Delete", within=app.find("dialog")).click()
    app.wait_gone("list item", "Back Yard")
    app.wait_until(lambda: backend.requests("DELETE", "/cameras/cam-yard"), timeout=10,
                   message="DELETE /cameras/cam-yard after the undo window")
