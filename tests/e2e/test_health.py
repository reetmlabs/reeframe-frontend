# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

from reeframe_e2e import flows


def test_health_shows_the_status_cards_and_the_server_log(signed_in, backend):
    app = signed_in
    flows.go_to(app, "System health")
    app.find("label", "Status: OK")
    app.find("push button", "Server memory: 63 %").click()
    app.find("heading", "Server memory")
    app.find("list item", "Logs").click()
    log = app.find("table", "Server log")
    app.find("table cell", "camera reconnecting", within=log)
    app.find("page tab", "Warnings and errors").click()
    app.wait_until(lambda: backend.requests("GET", "/system/logs?level=warn"),
                   message="GET /system/logs?level=warn")
    app.wait_until(lambda: not app.exists("table cell", "listening", within=log),
                   message="info lines filtered out")
