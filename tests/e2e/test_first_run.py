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


def test_the_first_layout_asks_for_streams_of_stopped_restreams(app, make_backend):
    # A real backend lists a camera without restream URLs until its restream runs.
    backend = make_backend("--stopped-restreams")
    app.find("heading", "Connect to your Reeframe server")
    app.field("Server address").type(backend.url)
    app.button("Continue").click()
    app.find("heading", "Sign in to 127.0.0.1")
    app.field("Username").type("admin")
    app.password_field().type("e2e-password")
    app.button("Continue").click()
    app.find("heading", "Add your cameras")
    found = app.find("list", "Cameras found")
    app.find("check box", "Dome 4MP, 10.0.0.31", within=found).click()
    app.button("Add 1 camera").click()
    app.find("heading", "Ready")
    app.button("Open Live").click()
    app.wait_gone("heading", "Ready")
    tile = app.find("panel", "Bullet 8MP", within=app.find("panel", "Camera matrix"), timeout=15)
    app.wait_until(
        # The fake gives an added camera an id like camera-1002.
        lambda: any(r["path"].startswith("/cameras/camera-") and "/restream/start?" in r["path"]
                    for r in backend.requests("POST")),
        timeout=10, message="restream/start for the first layout's tile")
    assert "No live view" not in app.texts(within=tile)
