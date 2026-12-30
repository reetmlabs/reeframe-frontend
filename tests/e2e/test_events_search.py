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


def test_an_events_clip_is_exported_through_jobs(signed_in):
    app = signed_in
    flows.go_to(app, "Events")
    events = app.find("list", "Events")
    app.find("list item", "Front Door", contains=True, within=events).click()
    app.button("Export clip").click()
    app.button("1 export saved", timeout=15).click()
    jobs = app.find("list", "Exports", within=app.find("dialog", "Exports"))
    # 10 s before the event to 30 s after it.
    app.find("list item", "Front Door", contains=True, within=jobs)
    assert app.find("list item", "(40 s)", contains=True, within=jobs)
