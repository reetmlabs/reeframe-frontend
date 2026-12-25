# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""The Community site limit as the Coordinator reports it: the fake backend
answers as a Coordinator with three sites, the third past the limit."""

from reeframe_e2e import flows


def sign_in_to_coordinator(app, backend):
    flows.go_to(app, "Sites")
    app.find("list item", "Coordinators").click()
    app.button("+ Add Coordinator").click()
    dialog = app.find("dialog")
    app.field("Coordinator URL", within=dialog).type(backend.url)
    app.button("Add", within=dialog).click()
    # The Coordinator sign-in opens by itself once the connection exists.
    app.field("Username").type("admin")
    app.password_field().type("e2e-password")
    app.button("Sign In").click()
    app.wait_gone("password text", timeout=10)
    app.find("list item", "Sites").click()
    app.find("list item", "Head office", timeout=10)


def test_a_site_past_the_limit_is_marked_and_opens_the_pro_explanation(app, backend):
    sign_in_to_coordinator(app, backend)
    app.find("list item", "Warehouse site, Pro required")
    app.find("list item", "Depot East")

    app.button("Learn more about Warehouse site").click()
    notice = app.find("alert", "Warehouse site", contains=True)
    assert "Nothing has been deleted" in notice.name
    app.button("Learn more")
    # The app never asks for a token for a site the Coordinator won't open.
    assert not backend.requests("POST", "/me/sites/site-warehouse/token")
    assert app.exists("list item", "Warehouse site, Pro required")


def test_registering_a_third_site_shows_the_refusal_in_the_dialog(app, backend):
    sign_in_to_coordinator(app, backend)
    app.button("+ Add Site").click()
    dialog = app.find("dialog")
    app.field("Display name", within=dialog).type("Yard")
    app.field("Address", within=dialog).type("https://yard.example")
    app.button("Register", within=dialog).click()

    notice = app.find("alert", "Community supports up to 2 sites", within=dialog, timeout=10)
    assert notice.showing
    app.button("Learn more", within=dialog)
    sent = backend.requests("POST", "/sites")
    assert sent and sent[-1]["body"] == {"name": "Yard", "be_url": "https://yard.example"}
    # Nothing was added and the dialog stays open where the user clicked.
    assert app.exists("push button", "Register", within=dialog)
    assert not app.exists("list item", "Yard")
