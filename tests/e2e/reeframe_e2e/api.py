# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""Sets up a backend, fake or real, through its API, the way an admin's
script would."""

import json
import ssl
import urllib.request


class Api:
    """Signed in to the backend at url (http or https) as name:password."""

    def __init__(self, url, login):
        self.url = url.rstrip("/")
        # The tests check certificates in the app, not here.
        self._context = ssl._create_unverified_context() if url.startswith("https") else None
        name, password = login.split(":", 1)
        self._token = self.call("POST", "/auth/login", {"username": name, "password": password},
                                token=False)["access_token"]

    def call(self, method, path, body=None, token=True):
        headers = {"Content-Type": "application/json"}
        if token:
            headers["Authorization"] = "Bearer " + self._token
        request = urllib.request.Request(self.url + path, method=method, headers=headers,
                                         data=None if body is None else json.dumps(body).encode())
        with urllib.request.urlopen(request, timeout=15, context=self._context) as reply:
            data = reply.read()
        return json.loads(data) if data else None

    def cameras(self):
        listed = self.call("GET", "/cameras")
        return listed if isinstance(listed, list) else listed.get("cameras", listed.get("items", []))

    def add_camera(self, name, rtsp_url, sub_rtsp_url=None):
        body = {"name": name, "rtsp_url": rtsp_url}
        if sub_rtsp_url:
            body["sub_rtsp_url"] = sub_rtsp_url
        return self.call("POST", "/cameras", body)["id"]

    def remove_camera(self, camera_id):
        self.call("DELETE", "/cameras/" + camera_id)
