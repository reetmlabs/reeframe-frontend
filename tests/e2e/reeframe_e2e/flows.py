# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""Steps several tests share, written the way a user would do them."""


def add_site(app, name, url):
    app.button("Sites").click()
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


def open_pipelines(app):
    """Opens the pipeline list from the sidebar's Pipelines group."""
    app.button("Pipelines").click()
    # The group and its first entry share the name; the entry is listed last.
    app.wait_until(lambda: len(app.all("push button", "Pipelines")) >= 2)
    app.all("push button", "Pipelines")[-1].click()
    return app.button("+ Add Pipeline")


def choose(app, combo, option):
    """Picks an option from a combo box's popup list."""
    combo.click()
    app.find("list item", option, within=app.find("dialog")).click()
    app.wait_until(lambda: combo.children() and combo.children()[0].text == option,
                   message=f"{combo.name} shows {option}")
