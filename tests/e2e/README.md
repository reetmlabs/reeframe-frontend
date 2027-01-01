<!--
SPDX-FileCopyrightText: 2026 Reeframe contributors
SPDX-License-Identifier: Apache-2.0
-->

# End-to-end tests

These tests start the real `reeframe-fe` binary and use it the way a person
would. They find controls in the accessibility tree (AT-SPI) by role and name,
click them with the mouse pointer, type with key events, and read what is on
screen. The app talks to `reeframe-fe-fakebackend`, which serves
`scenario.json` through `tests/cpp/FakeBackendServer` and keeps what the app
saves, so a camera added in one step is listed in the next.

Nothing here is installed or shipped.

## Running them

Build the app and the fake backend, then run the suite on a virtual display:

```sh
cmake --build build --target reeframe-fe reeframe-fe-fakebackend
tests/e2e/run.sh build            # all tests
tests/e2e/run.sh build -k camera  # pytest arguments pass through
```

`run.sh` starts Xvfb, a D-Bus session and the accessibility bus, and gives each
test its own HOME, so tests never touch your settings. On Debian or Ubuntu it
needs:

```sh
sudo apt-get install xvfb dbus at-spi2-core python3-gi gir1.2-atspi-2.0 python3-pytest
```

To run them without installing anything on the machine, use a clean
container instead (docker or podman). It mounts the source tree, the build
and the Qt the build used, read only, at the same paths:

```sh
tests/e2e/run-in-container.sh build            # all tests
QT_DIR=/path/to/Qt/6.10.1/gcc_64 tests/e2e/run-in-container.sh build -k login
```

The image (`tests/e2e/container/Dockerfile`) is Ubuntu 24.04 with the
packages above and the libraries the Qt xcb platform needs. The script finds
Qt from the build's `CMakeCache.txt` when `QT_DIR` is not set.

`test_live_real_backend.py` plays a camera of a real backend over WebRTC and
is skipped unless it is told where one runs. With the backend in a container
network, join it and name the backend, a user and a camera:

```sh
REEFRAME_E2E_NETWORK=reeframe-net \
REEFRAME_E2E_LIVE_BACKEND=https://reeframe:8080 \
REEFRAME_E2E_LIVE_LOGIN=admin:password \
REEFRAME_E2E_LIVE_CAMERA="Front door" \
tests/e2e/run-in-container.sh build -k real_backend
```

The camera's restreams must run, and the backend's WebRTC UDP socket must be
reachable from the app's container.

`test_installed_app.py` uses the same variables. It starts the app the way
`install.sh` leaves it, with the backend as the "This computer" site, and
goes from the certificate check to a camera playing over WebRTC in the full
view. The app reads that site from `/etc/reeframe/frontend-defaults.json`;
the test points `REEFRAME_FRONTEND_DEFAULTS` at its own copy instead. Both
tests run against `ghcr.io/reetmlabs/reeframe-backend:0.4.3` or later in its
default configuration:

```sh
REEFRAME_E2E_NETWORK=reeframe-net \
REEFRAME_E2E_LIVE_BACKEND=https://reeframe:8080 \
REEFRAME_E2E_LIVE_LOGIN=admin:password \
REEFRAME_E2E_LIVE_CAMERA="Front door" \
tests/e2e/run-in-container.sh build -k "installed or real_backend"
```

`tests/e2e/real-backend.sh` starts such a backend with a test camera
(mediamtx publishing an ffmpeg test pattern) in containers, and prints the
variables for the tests:

```sh
tests/e2e/real-backend.sh up 0.4.4 > backend.env
set -a; . ./backend.env; set +a
tests/e2e/run-in-container.sh build test_live_real_backend.py test_installed_app.py test_live_sessions.py
tests/e2e/live-session-test.sh build
tests/e2e/real-backend.sh down
```

`live-session-test.sh` runs `tst_LiveSessionReal` against that backend and
fails unless its frame-rate gate passed: 16 cameras on one WebRTC session at
20 fps or more each.

The Real backend E2E workflow does the same on GitHub. It only runs when
started by hand (Actions, Real backend E2E, Run workflow), with the backend
tag as input.

ImageMagick is optional. With it installed and `REEFRAME_E2E_ARTIFACTS` set to
a directory, a failing test leaves a screenshot and the app's log there. CI
uploads them as the `e2e-failures` artifact.

## Writing a test

- Use the fixtures in `conftest.py`: `app` is a fresh app, `backend` the fake
  backend, and `signed_in` the app with the fake backend added as a site and
  signed in. `app.session.relaunch()` restarts the app with the same HOME.
- Find things the way a screen reader would: `app.button("Save")`,
  `app.field("Name", within=dialog)`, `app.find("list item", "Front Door")`.
  Searches only see controls that are showing and wait up to ten seconds.
- Check what the app sent with `backend.requests("PATCH", "/cameras/cam-yard")`.
- Steps several tests share live in `reeframe_e2e/flows.py`.

When a control has no accessible name, add one in the QML rather than finding
it by position: `Accessible.name` on text fields and combo boxes, and
`Accessible.role: Accessible.Button` plus `Accessible.name` on hand-built
buttons. Labels the tests read get `Accessible.role: Accessible.StaticText`.
`python3 -m reeframe_e2e.dump <pid>` prints the tree of a running app.

## The fake backend

`scenario.json` holds the user, cameras, sources, destinations, a pipeline
with its nodes and runs, recordings and events. Strings such as
`{{now-3600}}` and `{{date-0}}` become times relative to the start of the
test. Every collection supports list, get, create, patch and delete. Like the
real backend, every route except `/health` and `/auth/*` needs a token the
fake issued, and a failed request answers `{"error": "..."}`.
