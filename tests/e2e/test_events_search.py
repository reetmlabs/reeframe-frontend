# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from reeframe_e2e import flows


def test_acknowledging_an_event_with_a_note(signed_in, backend):
    app = signed_in
    flows.go_to(app, "Events")
    events = app.find("list", "Events")
    row = app.find("list item", "Pipeline run failed", contains=True, within=events)
    assert row.description == "New"
    row.click()
    app.find("label", "Error: Transcoding to H.264 needs OpenH264, which is not installed.")
    app.field("Note").type("OpenH264 downloaded")
    app.button("Acknowledge").click()
    app.wait_until(lambda: backend.requests("POST", "/events/evt-sys-run/acknowledge"),
                   message="POST /events/evt-sys-run/acknowledge")
    body = backend.requests("POST", "/events/evt-sys-run/acknowledge")[-1]["body"]
    assert body == {"note": "OpenH264 downloaded"}
    app.find("label", "State: Acknowledged by admin")


def test_search_lists_a_lane_per_camera(signed_in):
    app = signed_in
    flows.go_to(app, "Search")
    lanes = app.find("list", "Camera lanes")
    app.find("list item", "Front Door", within=lanes)
    app.find("list item", "Back Yard", within=lanes)
    app.find("page tab", "Today").click()
    app.find("tree", "Cameras to search")
