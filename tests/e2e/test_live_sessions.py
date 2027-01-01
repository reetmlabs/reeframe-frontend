# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""The tiles of a site share its WebRTC live sessions: one session offers
16 video lines, a grid of 9 uses one session and a grid of 20 two, and tile
changes go to the lines the tiles hold instead of new sessions. Fallback to
the restream stays per tile.

The fake backend's sessions never connect. The tests at the end run against
a real backend and are skipped unless REEFRAME_E2E_LIVE_BACKEND, _LOGIN and
_CAMERA name one, like test_live_real_backend.py; they add cameras named
"Grid 02" to "Grid 20" for a while, with the camera's own streams."""

import re
import time

import pytest
from gi.repository import GLib

from reeframe_e2e import flows
from reeframe_e2e.api import Api
from reeframe_e2e.atspi import ElementNotFound
from test_cameras import camera_row
from test_live_real_backend import (BACKEND, CAMERA, FELL_BACK, LOGIN, STATES, live_log,  # noqa: F401
                                    log, sign_in_to_backend)
from test_live_transport import SESSIONS

EMPTY_TILE = "Drag a camera here"


def matrix(app):
    return app.find("panel", "Camera matrix")


def tiles(app):
    return [t for t in matrix(app).children() if t.role == "panel"]


def use_template(app, template):
    app.find("push button", "Grid template", contains=True).click()
    app.find("menu item", template).click()
    app.find("push button", f"Grid template, {template}", contains=True)


def fill(app, cameras):
    """Drops cameras that aren't on the grid yet on its empty tiles, until
    none is left, finding each in the list by name."""
    search = app.field("Search")
    for name in cameras:
        if not app.exists("label", EMPTY_TILE, within=matrix(app)):
            break
        if app.exists("panel", name, within=matrix(app)):
            continue
        search.type(name)
        # Tiles that start over rebuild their parts, so a drop may find the
        # empty tile gone or miss it; it is tried again.
        for attempt in range(3):
            try:
                camera_row(app, name).drag_to(app.find("label", EMPTY_TILE, within=matrix(app)))
                app.find("panel", name, within=matrix(app), timeout=5)
                break
            except (GLib.Error, ElementNotFound):
                if attempt == 2:
                    raise
    search.type("")


def grid_cameras(count):
    return [f"Grid {i:02}" for i in range(1, count + 1)]


def sessions_in(text):
    """The sessions the app opened, by the address each answer came with."""
    return set(re.findall(r"live session (/live/sessions/\S+) answer", text))


@pytest.mark.parametrize("count, template, sessions", [(9, "3×3", 1), (20, "5×5", 2)])
def test_a_grid_uses_one_session_per_16_tiles_and_each_tile_falls_back_alone(
        live_log, app, make_backend, count, template, sessions):  # noqa: F811
    backend = make_backend("--webrtc", "silent")
    api = Api(backend.url, "admin:e2e-password")
    names = grid_cameras(count)
    ids = [api.add_camera(name, "rtsp://10.0.0.99:554/" + name.replace(" ", "")) for name in names]
    flows.add_site(app, "E2E Site", backend.url)
    flows.sign_in(app, "admin", "e2e-password")
    flows.go_to(app, "Live")
    use_template(app, template)
    fill(app, names)

    # Opened again, the app starts every tile of the grid at once. Its
    # sessions are counted until a tile gives up on WebRTC and starts over.
    session = app.session
    app = session.relaunch()
    app.session = session
    ended = len(backend.requests("DELETE", SESSIONS + "/"))
    app.wait_until(lambda: "webrtc failed" in log(app), timeout=20, message="the tiles gave up on WebRTC")
    opened = log(app).split("webrtc failed", 1)[0].count("live session opened")
    assert opened == sessions
    assert len(tiles(app)) >= count

    # None connects, so each tile falls back to the restream on its own, and
    # the sessions, left without tiles, end. The fake's restream refuses as
    # well, and a tile then starts over with WebRTC, so its note shows only
    # for a moment; the log keeps each tile's restream open.
    def fell_back(camera_id):
        return re.search(rf"stream stalled: \S*/{camera_id}/\S* - \S*open: Connection refused", log(app))

    app.wait_until(lambda: all(fell_back(i) for i in ids), timeout=20,
                   message="every tile fell back to its restream")
    app.wait_until(lambda: len(backend.requests("DELETE", SESSIONS + "/")) >= ended + sessions,
                   message="the sessions ended")


# Against a real backend.

real = pytest.mark.skipif(not (BACKEND and LOGIN and CAMERA),
                          reason="set REEFRAME_E2E_LIVE_BACKEND, _LOGIN and _CAMERA")


@pytest.fixture
def grid_of_real_cameras():
    """The backend's camera and 19 more with its streams, removed afterwards."""
    api = Api(BACKEND, LOGIN)
    source = next(c for c in api.cameras() if c["name"] == CAMERA)
    added = [api.add_camera(name, source["rtsp_url"], source.get("sub_rtsp_url"))
             for name in grid_cameras(20)[1:]]
    yield [CAMERA] + grid_cameras(20)[1:]
    for camera_id in added:
        api.remove_camera(camera_id)


def all_play(app, names):
    """Every camera's tile shows video, and none fell back."""
    grid = matrix(app)
    app.wait_until(lambda: not any(app.exists("label", state, within=grid) for state in STATES),
                   timeout=30, message="every tile plays")
    # WebRTC gets three seconds to connect before the restream takes over.
    time.sleep(4)
    for name in names:
        tile = app.find("panel", name, within=grid)
        assert not any(app.exists("label", state, within=tile) for state in STATES), name
    assert not app.exists("label", FELL_BACK, contains=True)


@real
def test_real_tiles_share_sessions_and_change_cameras_without_reconnecting(
        grid_of_real_cameras, live_log, app):  # noqa: F811
    names = grid_of_real_cameras
    sign_in_to_backend(app)
    # The grid keeps the cameras the site showed first, in their order.
    use_template(app, "3×3")
    fill(app, names)
    shown = [tile.name for tile in tiles(app) if tile.name in names]
    assert len(shown) == 9
    all_play(app, shown)
    assert len(sessions_in(log(app))) == 1

    # Another camera dropped on a tile replaces it on the tile's line.
    spare = next(name for name in names if name not in shown)
    search = app.field("Search")
    search.type(spare)
    camera_row(app, spare).drag_to(app.find("panel", shown[0], within=matrix(app)))
    search.type("")
    shown = shown[1:] + [spare]
    all_play(app, shown)
    assert len([tile for tile in tiles(app) if tile.name in names]) == 9
    # The full view plays main on a line of its own.
    app.find("panel", spare, within=matrix(app)).double_click()
    app.find("heading", spare)
    app.wait_until(lambda: "live session plays main for main" in log(app),
                   timeout=15, message="the full view plays main")
    app.button("Minimize").click()
    app.wait_gone("heading", spare)
    assert len(sessions_in(log(app))) == 1
    assert "live session stop on mid" in log(app)

    # A bigger grid: the 17th tile opens the second session.
    use_template(app, "5×5")
    fill(app, names)
    assert len([tile for tile in tiles(app) if tile.name in names]) == 20
    all_play(app, names)
    assert len(sessions_in(log(app))) == 2
    assert FELL_BACK not in log(app)
