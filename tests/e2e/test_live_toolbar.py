# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from reeframe_e2e.atspi import press_key
from test_live_view import put_on_matrix


def test_a_grid_template_marks_the_profile_unsaved_until_saved(signed_in):
    app = signed_in
    put_on_matrix(app, "Front Door")
    app.find("push button", "Grid template, Custom", contains=True).click()
    app.find("menu item", "2×2").click()
    app.find("push button", "Grid template, 2×2", contains=True)
    profiles = app.find("list", "Profiles")
    row = app.find("list item", "Default", within=profiles)
    assert "unsaved changes" in row.description

    app.button("Save profile").click()
    app.wait_until(lambda: "unsaved changes" not in
                   app.find("list item", "Default", within=profiles).description,
                   message="the dot goes once saved")


def test_save_as_makes_a_new_profile_and_keys_load_profiles(signed_in):
    app = signed_in
    put_on_matrix(app, "Front Door")
    press_key("Escape")
    app.find("push button", "Save options").click()
    app.find("menu item", "Save profile as", contains=True).click()
    dialog = app.find("dialog", "Save profile as")
    app.field("Name", within=dialog).type("Entrances")
    app.button("Save", within=dialog).click()
    app.wait_gone("dialog", "Save profile as")
    profiles = app.find("list", "Profiles")
    entrances = app.find("list item", "Entrances", within=profiles)
    assert "Showing" in entrances.description
    assert "key 2" in entrances.description

    app.find("list item", "Default", within=profiles).click()
    app.wait_until(lambda: "Showing" in
                   app.find("list item", "Default", within=profiles).description,
                   message="Default loaded")


def test_a_tiles_menu_and_hover_row_act_on_that_tile(signed_in, backend):
    app = signed_in
    tile = put_on_matrix(app, "Front Door")
    tile.hover()
    for name in ("Enlarge", "Snapshot", "Replay last 30 seconds", "More actions"):
        app.find("push button", name, within=tile)
    # Front Door records in the fake backend.
    app.find("push button", "Stop recording", within=tile)

    tile.click(button=3)
    app.find("menu item", "Show in Search")
    assert not app.find("menu item", "Camera settings…").enabled
    app.find("menu item", "Remove from layout").click()
    app.wait_gone("panel", "Front Door")
