# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from reeframe_e2e import flows
from reeframe_e2e.atspi import press_key, press_keys


def header_titles(app, table):
    """The column titles right above a table, left to right."""
    top = table.extents()
    headers = [h for h in app.all("table column header")
               if abs(h.extents().y + h.extents().height - top.y) < 4
               and top.x <= h.extents().x < top.x + top.width]
    return [h.name for h in sorted(headers, key=lambda h: h.extents().x)]


def test_every_column_shows_its_own_title(signed_in):
    app = signed_in
    flows.go_to(app, "Users and roles")
    table = app.find("table", "Users")
    app.find("table column header", "Created")
    assert header_titles(app, table) == ["Username", "Role", "Status", "Created"]


def test_adding_and_deleting_a_user(signed_in, backend):
    app = signed_in
    flows.go_to(app, "Users and roles")
    table = app.find("table", "Users")
    app.find("table cell", "dana", within=table)
    press_keys("ctrl+n")
    dialog = app.find("dialog", "Add user")
    app.field("Username", within=dialog).type("night")
    # Qt gives password fields no accessible name: they are found in order.
    password, again = app.all("password text", within=dialog)
    password.type("guard-password")
    again.type("guard-password")
    app.button("Add user", within=dialog).click()
    app.wait_gone("dialog", "Add user")
    created = backend.requests("POST", "/users")[-1]["body"]
    assert created == {"username": "night", "password": "guard-password", "role": "viewer"}

    app.find("table cell", "night", within=table).click()
    app.find("heading", "night")
    press_key("Delete")
    dialog = app.find("dialog", "Delete user")
    app.button("Delete", within=dialog).click()
    app.wait_until(lambda: not app.exists("table cell", "night", within=table),
                   message="night gone from the table")
    assert backend.requests("DELETE", "/users/user-")


def test_roles_show_what_each_may_do_and_custom_roles_need_pro(signed_in):
    app = signed_in
    flows.go_to(app, "Users and roles")
    app.find("list item", "Roles").click()
    matrix = app.find("table", "Permissions of each role")
    app.find("table cell", "View activity log", within=matrix)
    app.button("Add role").click()
    app.find("alert", "Custom roles need Reeframe Pro.")
