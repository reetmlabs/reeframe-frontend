# Changelog

## Unreleased

### Changed

- Tiles share WebRTC live sessions. All tiles of a site, in every window,
  take a video line of one session (up to 16 each) instead of opening a
  session per tile, so a grid of 9 uses one backend session and a grid of
  20 uses two. Changing, moving or closing a camera, or its quality, is a
  message on the session, without reconnecting. A session ends 5 seconds
  after its last tile; when one drops, its tiles start over together on a
  new one. RTSP fallback and the Live video setting work per tile as before.
  Needs backend 0.4.4 or later, which sends 16 cameras on one session at
  full frame rate.

### Fixed

- The backend session of a WebRTC offer whose tiles went before the answer
  came is now ended.
- Live video comes back after the computer's network address changes, for
  example when it moves to another network. Before, the tiles froze on their
  last picture, because the WebRTC session kept sending to the old address
  and every request to the backend waited on a dead connection. A session
  that gets neither video nor a reply from the backend for 6 seconds, or no
  reply for 20 seconds, now starts over. Backends from 0.4.6 keep the
  session and send to the new address within a few seconds. After two
  health checks without a reply the app drops its connections to
  the backend and cancels the requests still waiting on them.
- A choice list next to the window's right edge, such as a site's Live
  video choice in Sites, stays inside the window (#73).
- In a low window the area icons on the left scroll above Settings instead
  of running over it and the status bar (#74).

## v0.4.1

Released 2027-01-01. Live video over WebRTC, the full German translation
and fixes. WebRTC live view needs backend 0.4.3 or later, which connects
with its default configuration; with an older backend the app plays over
RTSP/RTSPS as before.

### Added

- Live video over WebRTC. Each tile opens a live session on the camera's
  site (`POST /live/sessions`, through the site's own connection and
  sign-in), starts the camera on the session's `ctl` channel and decodes
  the video as before, on the GPU when VA-API is available. A tile that
  changes between the main and sub stream keeps its session and asks for
  the other quality. Needs backend 0.4.3 or later. Each site has a Live video
  setting in Sites: WebRTC (the default) plays over RTSP/RTSPS when WebRTC
  doesn't connect within 3 seconds, with a small RTSP note on the tile, and
  tries WebRTC again the next time; WebRTC only never falls back; RTSP/RTSPS
  never tries WebRTC. Recordings play as before.

### Fixed

- The tiles of the layout the first run builds showed "No live view" when
  the camera's restream wasn't already running, and never asked for it.
  A camera added to an empty tile of another matrix window had the same
  problem. Such a tile now asks for its stream (#68).
- The German translation covers the whole app again. About 1,170 strings
  added since the redesign showed in English; the translation files list
  them now, with German texts, and drop the entries of strings that are
  gone. A test fails on a German string that is missing or unfinished.
- The messages after starting an export said it shows under Jobs in the
  status bar. That entry is named Exports, and the messages say so now.
- Tables in the Users, Roles and Cameras areas showed the first column's
  title on every column in the release packages, and every header click
  sorted by the first column. Builds with Qt 6.8 took the delegate's
  column from a model role that had no header value.
- The certificate check now names the command the package and the Docker
  image ship: `sudo -u reeframe sh -c 'cd /var/lib/reeframe && vms-daemon
  fingerprint'`, or `docker exec reeframe vms-daemon fingerprint`.
- The two boxes on the first run page have padding again.
- The role list names the "talk" permission, in English and German, and
  says that the app can't yet talk through cameras or move PTZ cameras.
  The other role permissions are translated to German as well.
- Screen readers now hear the choice of a labelled drop-down, and the names
  of its options.

## v0.4.0

A new interface, and secure connections to sites.

### Security

- Sites use HTTPS by default. The first time the app reaches a server it
  shows the server's certificate fingerprint (SHA-256) and saves it once you
  trust it. A server that later shows another certificate is refused, and
  nothing is sent to it, sign-in included. Sites reached through a
  Coordinator use the usual certificate checks.
- First run on a fresh server asks for the server's setup token when it
  creates the first user, on the first run page and on the sign-in screen.
- Sign-in tokens for sites and the Coordinator are kept in the system
  keychain through QtKeychain. Where no keychain is available they stay in
  the app database, which only its owner can read. Tokens saved by earlier
  versions are moved over on first start.
- The Coordinator sign-in follows refresh token rotation: the new refresh
  token from every renewal replaces the old one in the keychain in the same
  write as the access token. Only one renewal runs at a time, and requests
  wait for it. When the Coordinator refuses the refresh token, the app signs
  out of it and says why on the sign-in prompt; when it can't be reached,
  the sign-in is kept and renewal is tried again.
- Live view plays RTSPS restreams through a small tunnel inside the app,
  which checks the site's saved certificate before any data is passed on.
  The restream password is no longer part of the stream address.

### New interface

- A new window layout: an icon column for the areas (Live, Search, Events,
  Cameras, Automation, Sites, Users and roles, Audit, System health), a top bar with the site, search and
  account menu, and a status bar for site, recording, stream, export and
  alert status. Brand palette and logo in dark, light and high contrast
  themes, with the Inter font.
- Keyboard first: every command has a shortcut, F1 shows them all, and a
  command palette opens on double Shift.
- Live: a restyled camera matrix with edge to edge video, hover actions and
  a right-click menu, profiles in a side panel, a new timeline with
  coverage, events, zoom and playback speed, and a date and time picker.
  Live tiles decode with FFmpeg, on the GPU through VA-API when available.
- Floating matrices: extra matrices and single cameras open in windows of
  their own, and the Live matrix and timeline float with Ctrl+Shift+D.
  Closing a floating matrix parks it in the profile; it reopens from the
  Matrices list in the Live toolbar.
- Cameras area with status filters, a camera table, a settings inspector and
  an Add cameras dialog for cameras found on the network or typed in.
- Events inbox with filters, playback and acknowledging, alert toasts and
  desktop notifications. Search with camera lanes, a preview player and clip
  export. Exports run through a Jobs list on the status bar.
- Settings is a window of sections that apply at once, with find. Users and
  roles, the activity log (Audit) and System health are new areas, shown
  only to users with the permission.
- Several sites at once in direct mode, each with its own sign-in, mixed
  layouts across sites, site badges on tiles, and one Coordinator deployment
  with several endpoints and failover.
- Switching sites or profiles asks about unsaved layout changes.

### Build

- Building needs libsecret-1-dev. The package bundles QtKeychain (BSD
  licence).

### Changed

- On first start the client adds every site listed in
  `/etc/reeframe/frontend-defaults.json`, not only the first, since direct
  mode now holds several sites.
- Live view signs in to the restream of a backend that asks for a login, as
  the reeflow backend does, with the credentials from
  `GET /restream/credentials`. Backends that answer 404 there, such as the
  GStreamer backend, play as before. The password is never logged or shown.
- The pipeline editor offers H.264 and AV1 for transcode and MP4 as the only
  output format for transcode and merge clips. VP9, H.265 and MKV are gone,
  since the reeflow backend does not write them.

### Fixed

- The camera list could stay empty for up to 30 seconds after signing in to
  a Coordinator, when the site's new connection took the place of the old
  one in memory.
- A pipeline's enable switch can be used again once the backend has taken
  the change. It stayed disabled until the list was reloaded.
- A wrong password on the sign-in screen shows the backend's message, such
  as "invalid username or password", instead of nothing.
- A camera dragged onto the matrix shows its name and recording badge on
  the tile right away.
- Triggering a pipeline lists its new run in Run History without reopening
  the pipeline.
- Run history, Run Detail and the pipeline list show their times again,
  such as run durations and a pipeline's creation date, which read as
  "1 Jan 1970". The backend sends them as RFC 3339 strings, which were read
  as numbers.
- Run Detail lists each node's result, so a failed transcode, watermark or
  merge clips job shows the backend's own message, for example about an AV1
  input or a missing OpenH264 library.

## v0.3.0

First installable release.

### Install

- Debian package `reeframe-frontend_0.3.0_amd64.deb` for Debian 12 and
  Ubuntu 24.04 (x86_64), with a `SHA256SUMS` file. It installs to
  `/opt/reeframe` with its own Qt 6.8.3, adds a `reeframe` command, and puts
  the client in the app menu. The release also carries the source tarballs of
  the bundled Qt modules and FFmpeg.
- On first start, when no site exists yet, the client adds the first site
  listed in `/etc/reeframe/frontend-defaults.json` and logs any others as
  skipped, since local mode holds one site. No credentials are stored; you
  sign in as usual. An invalid file is logged and ignored, and existing sites
  are never changed.

### Breaking

- Live view uses the backend's renamed restream API (`/cameras/{id}/restream/start|stop`,
  `main_restream_url`, `sub_restream_url`). It needs a backend with the same
  change (reetmlabs/reeframe-backend#22).

## v0.2.0

First public release. Version numbers match the Reeframe backend this client
is built against.

### Sites and sign-in

- Connect to sites directly (local mode, one site) or through one or more
  Coordinator connections (Coordinator mode, all sites the Coordinator lists).
- Sign-in, token refresh, and a Coordinator sign-in dialog.
- Backend health is polled every 5 seconds and shown in the top bar. A poll
  that gets no answer within 3 seconds counts as the backend being down.

### Cameras

- Add, edit, duplicate and delete cameras, with undo for deletes.
- Search, location field, thumbnails, and recording start and stop.
- The camera list and the selected tile stay in sync.

### Live view

- Tile matrix with drag and drop, resizable tiles that push their
  neighbours, and saved matrix profiles.
- Full-screen camera view that upgrades from the sub stream to the main
  stream.
- A tile that stops receiving frames for 5 seconds, or whose stream fails,
  shows "Connecting..." and requests a fresh relay from the backend. Failed
  relay requests are retried after 2, 4 and 8 seconds, then every 10
  seconds. Tiles also request fresh relays as soon as the backend recovers.
- Reconnect decisions are logged under the `reeframe.liveview` logging
  category.

### Recordings and playback

- Recordings panel with per-day summaries that refresh automatically.
- Multi-day timeline with zoom, pan, seeking and event markers.
- Playback of recorded footage in tiles and in full-screen view.

### Pipelines

- Pipeline list with validation counts and an enable toggle that stays off
  while a pipeline has errors.
- Graph editor with node palette, Fork nodes with several outputs, wheel
  and keyboard zoom and pan, and a problems panel with badges on the
  affected nodes.
- Configuration panels for triggers and events, transcode, watermark,
  encrypt, compress, snapshot, merge clips, notifications, and transports
  (SMB, S3 including custom endpoints, Slack, Telegram, email).
- Run history and run details that update live, with copyable errors and
  output.

### Sources and destinations

- Create, edit and delete sources and destinations, with undo for deletes.

### General

- Global search, undo for destructive actions, toast messages, and a system
  tray icon.
- Settings for camera overlays and an About page listing third-party
  licenses.
- English and partial German translations.
