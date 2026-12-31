// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveTransport.h"

namespace LiveTransport {

Mode modeFromString(const QString& value) {
    if (value == QLatin1String("webrtc-only"))
        return Mode::WebRtcOnly;
    if (value == QLatin1String("rtsp"))
        return Mode::Rtsp;
    return Mode::WebRtc;
}

QString modeName(Mode mode) {
    switch (mode) {
    case Mode::WebRtcOnly:
        return QStringLiteral("webrtc-only");
    case Mode::Rtsp:
        return QStringLiteral("rtsp");
    case Mode::WebRtc:
        break;
    }
    return QStringLiteral("webrtc");
}

Policy::Use Policy::start(Mode mode, bool webRtcAvailable) {
    m_mode = mode;
    m_fellBack = false;
    if (mode == Mode::Rtsp || (mode == Mode::WebRtc && !webRtcAvailable))
        m_use = Use::Rtsp;
    else
        m_use = Use::WebRtc;
    return m_use;
}

Policy::Use Policy::webRtcFailed() {
    if (m_use == Use::WebRtc && m_mode == Mode::WebRtc) {
        m_use = Use::Rtsp;
        m_fellBack = true;
    }
    return m_use;
}

} // namespace LiveTransport
