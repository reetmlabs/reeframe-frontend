# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from reeframe_e2e import flows


def test_a_new_event_shows_an_alert_and_play_opens_it_in_events(signed_in, backend):
    app = signed_in
    status = app.find("status bar", "Status")
    app.find("push button", "need attention", contains=True, within=status)
    event = backend.add_event("cam-front")
    toast = app.find("alert", "Motion on Front Door", contains=True, timeout=20)
    app.find("push button", "Play", within=toast).click()
    # Events opens with the new event in the inspector.
    app.find("list", "Events")
    app.find("heading", "Motion")
    app.find("label", "Camera: Front Door")
    assert event["id"].startswith("evt-new-")


def test_the_status_item_opens_needs_attention(signed_in):
    app = signed_in
    status = app.find("status bar", "Status")
    app.find("push button", "need attention", contains=True, within=status).click()
    app.find("page tab", "Needs attention", contains=True)
    app.find("list", "Events")
