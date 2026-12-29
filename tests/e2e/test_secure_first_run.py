# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

import hashlib
import ssl
from urllib.parse import urlparse


def fingerprint_of(url):
    """The server's certificate fingerprint, the way the app shows it."""
    address = urlparse(url)
    pem = ssl.get_server_certificate((address.hostname, address.port))
    digest = hashlib.sha256(ssl.PEM_cert_to_DER_cert(pem)).hexdigest().upper()
    return ":".join(digest[i:i + 2] for i in range(0, len(digest), 2))


def test_a_new_https_server_is_trusted_by_its_fingerprint_then_set_up_with_its_token(
        app, make_backend):
    backend = make_backend("--tls", "1", "--setup-token", "e2e-setup-token")
    assert backend.url.startswith("https://")
    app.find("heading", "Connect to your Reeframe server")
    # No scheme typed: https is meant.
    app.field("Server address").type(backend.url.removeprefix("https://"))
    app.button("Continue").click()

    # Nothing goes to the server before its certificate is trusted.
    app.find("heading", "Check the server's certificate")
    app.find(None, "Fingerprint " + fingerprint_of(backend.url))
    assert backend.requests() == []
    app.button("Trust this server").click()

    app.find("heading", "Sign in to 127.0.0.1")
    app.field("Username").type("owner")
    app.password_field().type("owner-password")
    app.button("Continue").click()
    # A fresh server asks for the token it printed when it was installed.
    app.field("Setup token").type("e2e-setup-token")
    app.button("Continue").click()
    app.find("heading", "Add your cameras")
    setup = backend.requests("POST", "/auth/setup")[-1]["body"]
    assert setup["setup_token"] == "e2e-setup-token"
    assert setup["username"] == "owner"


def test_a_changed_certificate_is_refused(app, make_backend, session):
    backend = make_backend("--tls", "1")
    app.field("Server address").type(backend.url)
    app.button("Continue").click()
    app.button("Trust this server").click()
    app.find("heading", "Sign in to 127.0.0.1")
    app.button("Skip").click()
    port = urlparse(backend.url).port
    backend.stop()

    # The same address now shows another certificate.
    other = make_backend("--tls", "2", "--port", str(port))
    app = session.relaunch()
    app.find("heading", "The server's certificate changed")
    app.find(None, "Fingerprint " + fingerprint_of(other.url))
    assert not app.exists("push button", "Trust this server")
    assert other.requests() == []
