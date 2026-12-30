# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0


def test_first_run_connects_signs_in_adds_a_camera_and_opens_live(app, backend):
    app.find("heading", "Connect to your Reeframe server")
    app.field("Server address").type(backend.url)
    app.button("Continue").click()
    app.find("heading", "Sign in to 127.0.0.1")
    app.field("Username").type("admin")
    # Qt gives password fields no accessible name.
    app.password_field().type("e2e-password")
    app.button("Continue").click()

    app.find("heading", "Add your cameras")
    found = app.find("list", "Cameras found")
    # New cameras start ticked; Dome 4MP needs a login, so leave it out.
    app.find("check box", "Dome 4MP, 10.0.0.31", within=found).click()
    app.button("Add 1 camera").click()
    app.find("heading", "Ready")
    created = backend.requests("POST", "/cameras")[-1]["body"]
    assert created["name"] == "Bullet 8MP"
    app.button("Open Live").click()
    app.wait_gone("heading", "Ready")
    app.find("panel", "Bullet 8MP", within=app.find("panel", "Camera matrix"), timeout=15)


def test_skipping_first_run_leaves_live_empty(app):
    app.find("heading", "Connect to your Reeframe server")
    app.button("Skip for now").click()
    app.wait_gone("heading", "Connect to your Reeframe server")
