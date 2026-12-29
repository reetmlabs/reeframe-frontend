# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""Starts the fake backend and the app for one test, each in its own sandbox."""

import json
import os
import signal
import ssl
import subprocess
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent.parent


def build_dir():
    path = os.environ.get("REEFRAME_BUILD_DIR")
    if not path:
        raise RuntimeError("set REEFRAME_BUILD_DIR to the build directory, or use tests/e2e/run.sh")
    return Path(path)


class FakeBackend:
    """args go to the fake backend, e.g. ("--deployment-id", "dep-other")."""

    def __init__(self, scenario=HERE / "scenario.json", args=()):
        self.proc = subprocess.Popen(
            [str(build_dir() / "reeframe-fe-fakebackend"), "--scenario", str(scenario), *args],
            stdout=subprocess.PIPE,
            text=True,
        )
        self.url = self.proc.stdout.readline().strip()
        if not self.url.startswith(("http://", "https://")):
            raise RuntimeError(f"fake backend didn't start: {self.url!r}")
        # The test's own requests: its certificate is self-signed, and the
        # app is the one under test for checking it.
        self._context = ssl._create_unverified_context() if self.url.startswith("https") else None

    def requests(self, method=None, path_prefix=""):
        """Requests the app sent so far, oldest first."""
        with urllib.request.urlopen(self.url + "/__fake/requests", timeout=5,
                                    context=self._context) as reply:
            seen = json.load(reply)
        return [
            r for r in seen
            if (method is None or r["method"] == method) and r["path"].startswith(path_prefix)
        ]

    def add_event(self, camera_id, event_type="motion_started"):
        """A new event happening now on the fake server."""
        request = urllib.request.Request(
            self.url + "/__fake/events", method="POST",
            data=json.dumps({"camera_id": camera_id, "event_type": event_type}).encode(),
            headers={"Content-Type": "application/json"})
        with urllib.request.urlopen(request, timeout=5, context=self._context) as reply:
            return json.load(reply)

    def stop(self):
        self.proc.send_signal(signal.SIGTERM)
        self.proc.wait(timeout=5)


class AppProcess:
    """The real desktop app with its own HOME, so every test starts fresh."""

    def __init__(self, sandbox: Path, env_overrides=None):
        self.home = sandbox / "home"
        for sub in ("config", "data", "cache", "Downloads"):
            (self.home / sub).mkdir(parents=True, exist_ok=True)
        self.log_path = sandbox / "app.log"
        env = dict(os.environ)
        env.update({
            "HOME": str(self.home),
            "XDG_CONFIG_HOME": str(self.home / "config"),
            "XDG_DATA_HOME": str(self.home / "data"),
            "XDG_CACHE_HOME": str(self.home / "cache"),
            "QT_LINUX_ACCESSIBILITY_ALWAYS_ON": "1",
            "QT_ACCESSIBILITY": "1",
            "QT_QPA_PLATFORM": "xcb",
            "LANG": "C.UTF-8",
            "LANGUAGE": "en",
        })
        env.update(env_overrides or {})
        self.log = open(self.log_path, "w")
        self.proc = subprocess.Popen(
            [str(build_dir() / "reeframe-fe")], env=env, stdout=self.log, stderr=subprocess.STDOUT
        )

    @property
    def pid(self):
        return self.proc.pid

    def stop(self):
        if self.proc.poll() is None:
            self.proc.send_signal(signal.SIGTERM)
            try:
                self.proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait()
        self.log.close()
