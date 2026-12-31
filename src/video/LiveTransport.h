// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QString>

// How a site's live video reaches the app, and when WebRTC gives way to the
// restream (RTSP or RTSPS).
namespace LiveTransport {

// A site's "Live video" setting.
enum class Mode {
    // WebRTC, falling back to the restream when it doesn't connect in time.
    WebRtc,
    // WebRTC and nothing else.
    WebRtcOnly,
    // The restream only.
    Rtsp,
};

// Stored as "webrtc", "webrtc-only" and "rtsp"; anything else is WebRtc.
Mode modeFromString(const QString& value);
QString modeName(Mode mode);

// How long WebRTC has to show its first frame before the restream is used.
inline constexpr int kConnectTimeoutMs = 3000;

// What one live view uses, from open() to close(). Each open() tries WebRTC
// again, even after an earlier fallback.
class Policy {
  public:
    enum class Use { WebRtc, Rtsp };

    // A new view. Without a way to reach WebRTC (no site for the stream),
    // Mode::WebRtc goes straight to the restream.
    Use start(Mode mode, bool webRtcAvailable);
    // WebRTC failed or didn't show a frame in time. Mode::WebRtc falls back
    // to the restream for the rest of this view; Mode::WebRtcOnly tries
    // WebRTC again.
    Use webRtcFailed();

    Use current() const { return m_use; }
    Mode mode() const { return m_mode; }
    // The view fell back from WebRTC to the restream.
    bool fellBack() const { return m_fellBack; }

  private:
    Mode m_mode = Mode::Rtsp;
    Use m_use = Use::Rtsp;
    bool m_fellBack = false;
};

} // namespace LiveTransport
