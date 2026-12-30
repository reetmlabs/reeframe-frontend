# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""A grid that mixes sites: each tile streams from its own site over that
site's session. Direct mode caps it at 2 sites unless every site reports
Pro; in Coordinator mode the Coordinator decides."""

from reeframe_e2e import flows
from test_cameras import camera_row

OTHER_SITES = "Cameras of other sites"
LABEL = "Pro Feature, for testing only"


def other_site_camera(app, camera, site):
    return app.find("list item", f"{camera}, {site}", within=app.find("list", OTHER_SITES))


def matrix(app):
    return app.find("panel", "Camera matrix")


def free_spot(app):
    """A point of the grid well clear of every tile, so a drop adds a tile
    instead of replacing one."""
    grid = matrix(app)
    tiles = [t.extents() for t in grid.children()]
    area = grid.extents()
    clear = 12
    for fx in (0.15, 0.5, 0.85):
        for fy in (0.15, 0.5, 0.85):
            x, y = area.x + int(area.width * fx), area.y + int(area.height * fy)
            if not any(t.x - clear <= x < t.x + t.width + clear
                       and t.y - clear <= y < t.y + t.height + clear for t in tiles):
                return x, y
    raise AssertionError("the grid has no free spot")


def place(app, camera, site):
    """Drags a camera onto free grid space from the active site's list or,
    for another site, from the Other sites list."""
    if app.exists("list item", camera, within=app.find("list", "Cameras")):
        row = camera_row(app, camera)
    else:
        row = other_site_camera(app, camera, site)
    row.drag_to(free_spot(app))


def add_signed_in_site(app, name, server):
    flows.add_site(app, name, server.url)
    flows.sign_in(app, "admin", "e2e-password")


def direct_sites(app, backend, make_backend, edition="community", count=2):
    """Head office (cameras "Front Door"), Depot East ("Depot Front Door")
    and, for count 3, Warehouse ("Warehouse Front Door")."""
    servers = [backend]
    if edition == "pro":
        backend = make_backend("--edition", "pro")
        servers = [backend]
    add_signed_in_site(app, "Head office", servers[0])
    for name, prefix in [("Depot East", "Depot"), ("Warehouse", "Warehouse")][: count - 1]:
        server = make_backend("--camera-prefix", prefix, "--edition", edition)
        servers.append(server)
        add_signed_in_site(app, name, server)
    flows.go_to(app, "Live")
    return servers


def test_two_direct_sites_share_a_grid_under_the_testing_label(app, backend, make_backend):
    head, depot = direct_sites(app, backend, make_backend)
    place(app, "Front Door", "Head office")
    assert not app.exists("label", LABEL)
    place(app, "Depot Front Door", "Depot East")
    app.find("label", LABEL)
    # The tile streams from its own site, through that site's session.
    app.wait_until(lambda: depot.requests("POST", "/cameras/cam-front/restream/start"),
                   message="the second site was asked for its stream")
    app.find(name="Depot Front Door", contains=True, within=matrix(app))


def test_a_third_direct_site_is_refused_inline(app, backend, make_backend):
    head, depot, warehouse = direct_sites(app, backend, make_backend, count=3)
    place(app, "Front Door", "Head office")
    place(app, "Depot Front Door", "Depot East")
    place(app, "Warehouse Front Door", "Warehouse")
    notice = app.find("alert", "Working on more than 2 sites", contains=True)
    assert "Reeframe Pro" in notice.name
    assert not warehouse.requests("POST", "/cameras/cam-front/restream/start")
    # The limit is the app's own: no server link, so no Learn more.
    assert not app.exists("push button", "Learn more", within=notice)


def test_three_direct_sites_that_all_report_pro_have_no_limit(app, backend, make_backend):
    servers = direct_sites(app, backend, make_backend, edition="pro", count=3)
    place(app, "Front Door", "Head office")
    place(app, "Depot Front Door", "Depot East")
    place(app, "Warehouse Front Door", "Warehouse")
    app.wait_until(lambda: servers[2].requests("POST", "/cameras/cam-front/restream/start"),
                   message="the third site was asked for its stream")
    assert not app.exists("label", LABEL)
    assert not app.exists("alert", "Working on more than 2 sites", contains=True)


def test_in_coordinator_mode_the_coordinator_decides(app, backend):
    # Community Coordinator: Head office (active, the first site) and Depot
    # East; Warehouse site is Pro only and never offered to the grid.
    flows.sign_in_to_coordinator(app, backend.url)
    flows.go_to(app, "Live")
    camera_row(app, "Front Door").drag_to(free_spot(app))
    other_site_camera(app, "Front Door", "Depot East").drag_to(free_spot(app))
    app.find("panel", "Front Door, Depot East", within=matrix(app))
    assert not app.exists("label", LABEL)
    assert not app.exists("list item", "Front Door, Warehouse site")


def test_another_sites_tile_enlarges_and_shows_that_sites_recordings(app, backend, make_backend):
    # The site added last is the active one, so Head office is the other site.
    head, depot = direct_sites(app, backend, make_backend)
    place(app, "Front Door", "Head office")
    place(app, "Depot Front Door", "Depot East")
    tile = app.find("panel", "Front Door, Head office", within=matrix(app))
    tile.hover()
    app.button("Enlarge", within=tile).click()
    app.find("heading", "Front Door · Head office")
    # Its recordings come from its own site, by that site's camera id.
    app.button("Recordings").click()
    app.wait_until(lambda: head.requests("GET", "/cameras/cam-front/recordings"),
                   message="the camera's own site was asked for its recordings")
    app.button("Minimize").click()
    app.wait_gone("heading", "Front Door · Head office")


def test_the_status_bar_sums_up_the_sites_of_the_layout(app, backend, make_backend):
    direct_sites(app, backend, make_backend)
    place(app, "Front Door", "Head office")
    place(app, "Depot Front Door", "Depot East")
    item = app.find("push button", "2 sites in this layout", contains=True)
    item.click()
    popup = app.find("dialog")
    app.find("heading", "Sites in this layout", within=popup)
    app.find("list item", "Head office: Signed in as admin", within=popup)
    app.find("list item", "Depot East: Signed in as admin", within=popup)
    app.button("Close", within=popup).click()
    app.wait_gone("heading", "Sites in this layout")
