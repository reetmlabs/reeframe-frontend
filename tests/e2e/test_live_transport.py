# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""Live video over WebRTC first, the restream when WebRTC doesn't come up,
as each site's "Live video" setting says."""

from reeframe_e2e import flows
from test_live_view import put_on_matrix

SESSIONS = "/live/sessions"
NOT_OFFERED = "This site doesn't offer WebRTC yet, so this camera plays over RTSP"


def live_video_setting(app, site="E2E Site"):
    flows.go_to(app, "Sites")
    return app.find("combo box", f"Live video for {site}")


def shows(app, combo, option):
    app.wait_until(lambda: combo.description == option,
                   message=f"{combo.name} shows {option}")


def test_a_site_without_webrtc_plays_over_rtsp_and_says_so(signed_in, backend):
    app = signed_in
    tile = put_on_matrix(app, "Front Door")
    app.wait_until(lambda: backend.requests("POST", SESSIONS), message="WebRTC offered first")
    app.find("label", NOT_OFFERED, within=tile)
    app.wait_until(lambda: backend.requests("POST", "/cameras/cam-front/restream/start?quality=sub"),
                   message="sub restream requested")


def test_rtsp_only_never_offers_webrtc_and_is_kept(signed_in, backend):
    app = signed_in
    setting = live_video_setting(app)
    shows(app, setting, "WebRTC")
    flows.choose(app, setting, "RTSP/RTSPS")

    app = app.session.relaunch()
    setting = live_video_setting(app)
    shows(app, setting, "RTSP/RTSPS")

    flows.go_to(app, "Live")
    tile = put_on_matrix(app, "Front Door")
    app.wait_until(lambda: backend.requests("POST", "/cameras/cam-front/restream/start?quality=sub"),
                   message="sub restream requested")
    assert not backend.requests("POST", SESSIONS)
    assert not app.exists("label", NOT_OFFERED, within=tile)
