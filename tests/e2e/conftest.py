# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

import os
import shutil
import subprocess

import pytest

from reeframe_e2e.atspi import App
from reeframe_e2e.processes import AppProcess, FakeBackend
from reeframe_e2e import flows

ARTIFACTS = os.environ.get("REEFRAME_E2E_ARTIFACTS")


@pytest.hookimpl(hookwrapper=True)
def pytest_runtest_makereport(item, call):
    outcome = yield
    report = outcome.get_result()
    setattr(item, "rep_" + report.when, report)


@pytest.fixture
def backend():
    server = FakeBackend()
    yield server
    server.stop()


@pytest.fixture
def make_backend():
    """Starts more fake backends, e.g. another endpoint or another site."""
    started = []

    def make(*args):
        server = FakeBackend(args=args)
        started.append(server)
        return server

    yield make
    for server in started:
        server.stop()


class Session:
    """The app process of one test, which a test can restart with the same HOME."""

    def __init__(self, sandbox):
        self.sandbox = sandbox
        self.process = AppProcess(sandbox)

    def relaunch(self):
        self.process.stop()
        self.process = AppProcess(self.sandbox)
        return App(self.process.pid)


@pytest.fixture
def session(tmp_path):
    return Session(tmp_path)


@pytest.fixture
def app(request, session):
    try:
        found = App(session.process.pid)
        found.session = session
        yield found
    finally:
        process = session.process
        failed = getattr(request.node, "rep_call", None) is not None and request.node.rep_call.failed
        if failed and ARTIFACTS:
            out = os.path.join(ARTIFACTS, request.node.name)
            os.makedirs(out, exist_ok=True)
            if shutil.which("import"):
                subprocess.run(["import", "-window", "root", os.path.join(out, "screen.png")],
                               check=False)
        process.stop()
        if failed and ARTIFACTS:
            shutil.copy(process.log_path, os.path.join(out, "app.log"))


@pytest.fixture
def signed_in(app, backend):
    """The app with the fake backend added as a site and signed in."""
    flows.add_site(app, "E2E Site", backend.url)
    flows.sign_in(app, "admin", "e2e-password")
    flows.go_to(app, "Live")
    return app
