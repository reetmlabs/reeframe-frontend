# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""Steps several tests share, written the way a user would do them."""


def go_to(app, area):
    """Opens an area from the icon column, e.g. "Live" or "Automation"."""
    app.find("page tab", area, within=app.find("page tab list", "Areas")).click()


def add_site(app, name, url):
    go_to(app, "Sites")
    app.button("+ Add Site").click()
    dialog = app.find("dialog")
    app.field("Display name", within=dialog).type(name)
    app.field("URL", within=dialog).type(url)
    app.button("Test", within=dialog).click()
    app.find("label", "Connected", contains=True, within=dialog)
    app.button("Add", within=dialog).click()
    app.wait_gone("dialog")


def sign_in(app, username, password):
    app.field("Username").type(username)
    app.password_field().type(password)
    app.button("Connect").click()
    app.wait_gone("password text", timeout=10)


def sign_in_to_coordinator(app, url):
    """Starts Coordinator mode at url and signs in as the scenario's admin."""
    go_to(app, "Sites")
    app.find("list item", "Coordinator").click()
    app.button("+ Add Coordinator").click()
    dialog = app.find("dialog")
    app.field("Coordinator URL", within=dialog).type(url)
    app.button("Add", within=dialog).click()
    # The Coordinator sign-in opens by itself once the connection exists.
    app.field("Username").type("admin")
    app.password_field().type("e2e-password")
    app.button("Sign In").click()
    app.wait_gone("password text", timeout=10)


def open_pipelines(app):
    """Opens the pipeline list in Automation."""
    go_to(app, "Automation")
    app.find("list item", "Pipelines").click()
    return app.button("+ Add Pipeline")


def choose(app, combo, option):
    """Picks an option from a combo box's popup list."""
    combo.click()
    app.find("list item", option, within=app.find("dialog")).click()
    app.wait_until(lambda: combo.description == option
                   or (combo.children() and combo.children()[0].text == option),
                   message=f"{combo.name} shows {option}")
