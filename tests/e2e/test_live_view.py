# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from test_cameras import camera_row


def put_on_matrix(app, camera):
    matrix = app.find("panel", "Camera matrix")
    camera_row(app, camera).drag_to(matrix)
    return app.find("panel", camera, within=matrix)


def test_dragging_a_camera_onto_the_matrix_starts_its_sub_stream(signed_in, backend):
    app = signed_in
    tile = put_on_matrix(app, "Front Door")
    app.wait_until(lambda: backend.requests("POST", "/cameras/cam-front/restream/start?quality=sub"),
                   message="sub restream requested")
    # The fake restream refuses connections, so the tile keeps reconnecting.
    app.find("label", "Connecting…", within=tile)


def test_double_clicking_a_tile_opens_the_full_view_on_the_main_stream(signed_in, backend):
    app = signed_in
    put_on_matrix(app, "Front Door").double_click()
    app.find("heading", "Front Door")
    app.wait_until(lambda: backend.requests("POST", "/cameras/cam-front/restream/start?quality=main"),
                   message="main restream requested")
    app.find("push button", "Stop Recording")

    app.button("Minimize").click()
    app.wait_gone("heading", "Front Door")
    app.find("panel", "Front Door", within=app.find("panel", "Camera matrix"))


def test_recording_can_be_stopped_from_the_full_view(signed_in, backend):
    app = signed_in
    put_on_matrix(app, "Front Door").double_click()
    app.button("Stop Recording").click()
    app.button("Start Recording")
    assert backend.requests("POST", "/cameras/cam-front/recording/stop")
