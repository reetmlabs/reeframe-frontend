# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from reeframe_e2e.atspi import press_key


def open_jump(app):
    app.button("Jump to time", within=app.find("tool bar", "Timeline")).click()
    return app.find("dialog", "Jump to time")


def test_jump_to_time_marks_recorded_days_and_moves_the_playhead(signed_in, backend):
    app = signed_in
    dialog = open_jump(app)
    # Today recorded in the scenario; the day's name says so.
    app.find("push button", ", today, has recordings", contains=True, within=dialog)
    app.wait_until(lambda: backend.requests("GET", "/recordings/daily-summary?camera_ids="),
                   message="recorded days asked")
    app.find("label", "Time zone", contains=True, within=dialog)

    app.button("1 h ago", within=dialog).click()
    app.button("Go to time", within=dialog).click()
    app.wait_gone("dialog", "Jump to time")
    assert app.find("tool bar", "Timeline")
    # Playback: the bar now offers going back to live.
    app.find("label", "Playback", contains=True)


def test_jump_to_time_by_keyboard(signed_in):
    app = signed_in
    dialog = open_jump(app)
    calendar = app.find("table", "Calendar", within=dialog)
    assert calendar.focused
    press_key("Left")
    app.wait_until(lambda: "today" not in app.find("table", "Calendar", within=dialog).description,
                   message="the day before is selected")
    press_key("Return")
    app.wait_gone("dialog", "Jump to time")


def test_escape_closes_the_jump(signed_in):
    app = signed_in
    open_jump(app)
    press_key("Escape")
    app.wait_gone("dialog", "Jump to time")
