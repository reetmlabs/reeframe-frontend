// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "CameraTileState.h"
#include <QDateTime>

CameraTileState::CameraTileState(QObject* parent) : QObject(parent) {
    update();
}

template <typename T> void CameraTileState::set(T& field, const T& value) {
    if (field == value)
        return;
    field = value;
    emit inputsChanged();
    update();
}

void CameraTileState::setCameraKey(const QString& key) {
    if (m_cameraKey != key)
        m_hadVideo = false;
    set(m_cameraKey, key);
}
void CameraTileState::setLive(bool live) {
    set(m_live, live);
    emit playbackTimeChanged();
}
void CameraTileState::setInstant(const QString& instant) {
    if (m_instant == instant)
        return;
    m_instant = instant;
    emit inputsChanged();
    emit playbackTimeChanged();
}
void CameraTileState::setStreaming(bool streaming) { set(m_streaming, streaming); }
void CameraTileState::setWantsStream(bool wants) { set(m_wantsStream, wants); }
void CameraTileState::setSiteSignedOut(bool signedOut) { set(m_siteSignedOut, signedOut); }
void CameraTileState::setSiteName(const QString& name) { set(m_siteName, name); }
void CameraTileState::setPlaybackState(const QString& state) { set(m_playbackState, state); }
void CameraTileState::setWidth(qreal width) { set(m_width, width); }

void CameraTileState::update() {
    if (!m_wantsStream)
        m_hadVideo = false;
    if (m_live && m_streaming)
        m_hadVideo = true;

    Kind kind;
    if (m_siteSignedOut)
        kind = SignIn;
    else if (!m_live)
        kind = m_playbackState == QLatin1String("ready")   ? Video
             : m_playbackState == QLatin1String("gap")     ? NoFootage
             : m_playbackState == QLatin1String("error")   ? PlaybackError
                                                           : Loading;
    else if (m_streaming)
        kind = Video;
    else if (!m_wantsStream)
        kind = NoLiveView;
    else
        kind = m_hadVideo ? Reconnecting : Connecting;

    const bool compactNow = compact();
    if (kind == m_kind && compactNow == m_compact)
        return;
    m_kind = kind;
    m_compact = compactNow;
    emit stateChanged();
}

QString CameraTileState::icon() const {
    switch (m_kind) {
    case Connecting:
    case Loading: return QStringLiteral("loader-2");
    case Reconnecting:
    case PlaybackError: return QStringLiteral("alert-triangle");
    case NoLiveView: return QStringLiteral("video-off");
    case SignIn: return QStringLiteral("lock");
    case NoFootage: return QStringLiteral("clock");
    case Video: break;
    }
    return {};
}

QString CameraTileState::title() const {
    switch (m_kind) {
    case Connecting: return tr("Connecting…");
    case Reconnecting: return tr("Reconnecting");
    case NoLiveView: return tr("No live view");
    case SignIn: return tr("Sign in to %1").arg(m_siteName);
    case Loading: return tr("Loading…");
    case NoFootage: return tr("No recording at this time");
    case PlaybackError: return tr("Playback error");
    case Video: break;
    }
    return {};
}

QString CameraTileState::playbackTime() const {
    if (m_live)
        return {};
    const QDateTime at = QDateTime::fromString(m_instant, Qt::ISODateWithMs);
    return at.isValid() ? at.toLocalTime().toString(QStringLiteral("HH:mm:ss")) : QString();
}
