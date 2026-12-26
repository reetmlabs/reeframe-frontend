# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from reeframe_e2e import flows
from reeframe_e2e.atspi import press_keys


def test_editing_a_camera_in_the_inspector_saves_only_what_changed(signed_in, backend):
    app = signed_in
    flows.go_to(app, "Cameras")
    table = app.find("table", "Cameras")
    assert app.find("table cell", "Recording", within=table)
    app.find("table cell", "Back Yard", within=table).click()
    app.find("heading", "Back Yard")
    app.field("Location").type("Garden gate")
    app.button("Save").click()
    app.wait_until(lambda: backend.requests("PATCH", "/cameras/cam-yard"),
                   message="PATCH /cameras/cam-yard")
    patch = backend.requests("PATCH", "/cameras/cam-yard")[-1]["body"]
    assert patch == {"description": "Garden gate"}
    app.find("table cell", "Garden gate", within=table)


def test_adding_cameras_found_on_the_network(signed_in, backend):
    app = signed_in
    flows.go_to(app, "Cameras")
    app.find("table", "Cameras")
    press_keys("ctrl+n")
    dialog = app.find("dialog", "Add cameras")
    fisheye = app.find("check box", "Fisheye, 10.0.0.21", within=dialog)
    assert fisheye.description == "Already added as Front Door"
    # Only the camera that needs no login.
    app.find("check box", "Dome 4MP, 10.0.0.31", within=dialog).click()
    app.button("Add 1 camera", within=dialog).click()
    app.wait_gone("dialog", "Add cameras")
    created = backend.requests("POST", "/cameras")[-1]["body"]
    assert created["name"] == "Bullet 8MP"
    assert created["rtsp_url"] == "rtsp://10.0.0.32:554/main"
    app.find("table cell", "Bullet 8MP", within=app.find("table", "Cameras"))
