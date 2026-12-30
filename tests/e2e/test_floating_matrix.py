# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from reeframe_e2e.atspi import press_keys
from test_live_view import put_on_matrix


def test_the_matrix_floats_into_its_own_window_and_docks_back(signed_in):
    app = signed_in
    press_keys("ctrl+shift+d")
    app.find("label", "is in its own window.", contains=True)
    # The timeline stays in the main window.
    app.find("tool bar", "Timeline", contains=True)
    bar = app.find("tool bar", "Floating matrix", contains=True)
    # The grid menu in the window's own toolbar.
    app.find("push button", "Grid template", contains=True, within=bar).click()
    app.find("menu item", "2×2").click()
    app.find("push button", "Grid template, 2×2", contains=True, within=bar)
    app.find("push button", "Dock back", within=bar).click()
    app.wait_until(lambda: not app.exists("label", "is in its own window.", contains=True),
                   message="the matrix is back in Live")


def test_a_second_matrix_takes_a_camera_swaps_and_is_removed(signed_in):
    app = signed_in
    app.button("Window options").click()
    app.find("menu item", "New floating matrix").click()
    bar = app.find("tool bar", "matrix 2", contains=True)
    app.find("push button", "Add camera", within=bar).click()
    app.find("menu item", "Front Door").click()
    app.find("label", "Unsaved changes", within=bar)
    app.find("push button", "Save profile", within=bar).click()
    app.wait_gone("label", "Unsaved changes")
    # Docking it puts the profile's own matrix into its window.
    app.find("push button", "Dock back", within=bar).click()
    app.find("tool bar", "Floating matrix: Default")
    app.wait_gone("tool bar", "matrix 2", contains=True)
    # Docking Default back floats matrix 2 again; Remove matrix asks first,
    # since it has a camera.
    app.find("push button", "Dock back", within=app.find("tool bar", "Floating matrix: Default")).click()
    bar = app.find("tool bar", "matrix 2", contains=True)
    app.find("push button", "Remove matrix", within=bar).click()
    app.find("push button", "Remove", within=app.find("dialog", "Remove matrix")).click()
    app.wait_gone("tool bar", "matrix 2", contains=True)
    assert not app.exists("label", "is in its own window.", contains=True)


def test_a_camera_opens_in_its_own_window(signed_in):
    app = signed_in
    tile = put_on_matrix(app, "Front Door")
    tile.click(button=3)
    app.find("menu item", "Open in new window").click()
    bar = app.find("tool bar", "Camera window")
    app.find("heading", "Front Door", within=bar)
    app.find("push button", "Close", within=bar).click()
    app.wait_gone("tool bar", "Camera window")
