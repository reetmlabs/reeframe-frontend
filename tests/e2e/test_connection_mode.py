# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""One connection mode at a time: several direct sites, or one Coordinator
reached at endpoints of the same deployment."""

from reeframe_e2e import flows


def test_direct_mode_holds_several_sites_each_with_its_own_sign_in(app, backend, make_backend):
    second = make_backend()
    flows.add_site(app, "Depot East", backend.url)
    flows.sign_in(app, "admin", "e2e-password")
    flows.add_site(app, "Head office", second.url)
    app.find("heading", "Sign in to Head office")
    flows.sign_in(app, "admin", "e2e-password")

    flows.go_to(app, "Sites")
    app.find(name="Depot East")
    app.find(name="Head office")
    assert app.button("+ Add Site").showing
    assert second.requests("POST", "/auth/login")


def test_switching_to_a_coordinator_asks_first_and_names_what_goes(app, backend):
    flows.add_site(app, "Depot East", backend.url)
    flows.sign_in(app, "admin", "e2e-password")
    flows.go_to(app, "Sites")

    app.button("Use a Coordinator instead…").click()
    dialog = app.find("dialog")
    app.find("heading", "Use a Coordinator instead?", within=dialog)
    text = app.find("label", "Depot East", contains=True, within=dialog)
    assert "Nothing is deleted on any server" in text.name
    app.button("Cancel", within=dialog).click()
    app.wait_gone("heading", "Use a Coordinator instead?")
    app.find(name="Depot East")

    app.button("Use a Coordinator instead…").click()
    app.button("Remove and switch", within=app.find("dialog")).click()
    # The direct site is gone and Add Coordinator opens next.
    app.field("Coordinator URL", within=app.find("dialog"))
    assert not app.exists(name="Depot East")


def test_an_endpoint_of_the_same_deployment_is_added(app, backend, make_backend):
    same = make_backend()
    flows.sign_in_to_coordinator(app, backend.url)
    app.button("Add endpoint").click()
    dialog = app.find("dialog")
    app.field("Endpoint address", within=dialog).type(same.url)
    app.button("Add", within=dialog).click()
    app.wait_gone("heading", "Add endpoint", timeout=10)
    app.find("list item", same.url)
    app.find("list item", backend.url + ", in use")
    # Endpoints are connection details: there is still one sign-in.
    assert len(app.all("push button", "Sign out")) == 1


def test_an_endpoint_of_another_deployment_is_refused(app, backend, make_backend):
    other = make_backend("--deployment-id", "dep-other", "--issuer", "https://other.example")
    flows.sign_in_to_coordinator(app, backend.url)
    app.button("Add endpoint").click()
    dialog = app.find("dialog")
    app.field("Endpoint address", within=dialog).type(other.url)
    app.button("Add", within=dialog).click()
    app.find("alert", "This server belongs to a different Coordinator.", within=dialog,
             timeout=10)
    assert not app.exists("list item", other.url)


def test_an_endpoint_that_cannot_be_verified_is_refused(app, backend, make_backend):
    silent = make_backend("--deployment-id", "")
    flows.sign_in_to_coordinator(app, backend.url)
    app.button("Add endpoint").click()
    dialog = app.find("dialog")
    app.field("Endpoint address", within=dialog).type(silent.url)
    app.button("Add", within=dialog).click()
    notice = app.find("alert", "Can't verify", contains=True, within=dialog, timeout=10)
    assert silent.url in notice.name


def test_sign_out_only_signs_this_app_out(app, backend):
    flows.sign_in_to_coordinator(app, backend.url)
    app.button("Sign out").click()
    app.button("Sign in")
    # POST /logout would sign out every device of the user.
    assert not backend.requests("POST", "/logout")


def test_signing_out_on_all_devices_asks_first(app, backend):
    flows.sign_in_to_coordinator(app, backend.url)
    app.button("Sign out on all devices…").click()
    dialog = app.find("dialog")
    app.find("heading", "Sign out on all devices?", within=dialog)
    text = app.find("label", "every device", contains=True, within=dialog)
    assert "this one included" in text.name
    app.button("Cancel", within=dialog).click()
    app.wait_gone("heading", "Sign out on all devices?")
    assert not backend.requests("POST", "/logout")

    app.button("Sign out on all devices…").click()
    app.button("Sign out everywhere", within=app.find("dialog")).click()
    app.wait_gone("heading", "Sign out on all devices?", timeout=10)
    assert backend.requests("POST", "/logout")
    app.button("Sign in")
