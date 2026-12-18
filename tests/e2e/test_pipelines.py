# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from reeframe_e2e import flows


def open_motion_clips(app):
    flows.open_pipelines(app)
    app.button("Motion Clips").click()


def test_changing_the_transcode_codec_saves_the_node(signed_in, backend):
    app = signed_in
    open_motion_clips(app)
    app.button("Edit graph").click()
    app.button("Transcode").click()

    codec = app.find("combo box", "Codec")
    assert codec.children()[0].text == "H.264"
    flows.choose(app, codec, "AV1")
    app.button("Save").click()
    app.find("label", "Saved")

    patch = backend.requests("PATCH", "/pipelines/pl-clips/nodes/node-transcode")[-1]["body"]
    assert patch["action_config"]["codec"] == "av1"
    assert patch["action_config"]["output_format"] == "mp4"


def test_the_editor_offers_only_the_codecs_the_backend_writes(signed_in):
    app = signed_in
    open_motion_clips(app)
    app.button("Edit graph").click()
    app.button("Transcode").click()
    app.find("combo box", "Codec").click()
    options = [item.name for item in app.all("list item", within=app.find("dialog"))]
    assert options == ["H.264", "AV1"]


def test_run_detail_shows_why_a_node_failed(signed_in):
    app = signed_in
    open_motion_clips(app)
    app.find("push button", "failed run at", contains=True).click()
    app.find("heading", "Run Detail")
    error = app.find("label", "Error")
    assert "this clip is AV1" in error.description

    app.button("Node node-transcode, failed").click()
    node_error = app.field("Node error")
    assert node_error.text == "transcode: media error: this clip is AV1"


def test_triggering_a_pipeline_adds_a_run(signed_in, backend):
    app = signed_in
    open_motion_clips(app)
    app.find("push button", "run at", contains=True)
    runs_before = len(app.all("push button", "run at", contains=True))
    app.button("Trigger →").click()
    app.button("Trigger", within=app.find("dialog")).click()
    app.find("label", "Run queued")
    assert backend.requests("POST", "/pipelines/pl-clips/trigger")
    app.wait_until(lambda: len(app.all("push button", "run at", contains=True)) == runs_before + 1,
                   message="the new run listed")


def test_a_pipeline_can_be_turned_off_and_on_again(signed_in, backend):
    app = signed_in
    flows.open_pipelines(app)
    row = app.button("Motion Clips")
    switch = app.find("check box", "Enabled", within=row)
    assert switch.checked

    switch.click()
    app.wait_until(lambda: backend.requests("POST", "/pipelines/pl-clips/disable"),
                   message="disable request")
    # The switch answers again once the backend has.
    app.wait_until(lambda: switch.enabled and not switch.checked, message="switch off and usable")

    switch.click()
    app.wait_until(lambda: backend.requests("POST", "/pipelines/pl-clips/enable"),
                   message="enable request")
    app.wait_until(lambda: switch.enabled and switch.checked, message="switch on and usable")
