# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from reeframe_e2e import flows


def test_a_new_site_asks_for_a_login_and_signs_in(app, backend):
    flows.add_site(app, "E2E Site", backend.url)
    app.find("heading", "Sign in to E2E Site")
    flows.sign_in(app, "admin", "e2e-password")

    logins = backend.requests("POST", "/auth/login")
    assert logins and logins[-1]["body"]["username"] == "admin"
    # The camera list loads once the session exists.
    app.find(name="Front Door", contains=True)


def test_a_wrong_password_shows_the_backends_error(app, backend):
    flows.add_site(app, "E2E Site", backend.url)
    app.field("Username").type("admin")
    app.password_field().type("not-the-password")
    app.button("Connect").click()
    error = app.find("alert", timeout=10)
    assert "invalid username or password" in error.name
    assert app.password_field().showing
