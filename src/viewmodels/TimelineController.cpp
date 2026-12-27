// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "TimelineController.h"

#include <QElapsedTimer>

namespace {
qint64 monotonicMs() {
    static QElapsedTimer clock = [] {
        QElapsedTimer t;
        t.start();
        return t;
    }();
    return clock.elapsed();
}
} // namespace

void TimelineController::seekTo(const QString& instant, const QString& cameraId) {
    seekKeepingState(instant, cameraId);
    setPlaying(true);
}

// The order matters to the tiles: scope, then instant, then live, as the
// tiles react to each change on its own.
void TimelineController::seekKeepingState(const QString& instant, const QString& cameraId) {
    m_video.clear();
    if (m_scope != cameraId) {
        m_scope = cameraId;
        emit scopeCameraIdChanged();
    }
    if (m_instant != instant) {
        m_instant = instant;
        emit currentInstantChanged();
    }
    if (m_live) {
        m_live = false;
        emit isLiveChanged();
    }
}

void TimelineController::goLive() {
    m_video.clear();
    if (!m_live) {
        m_live = true;
        emit isLiveChanged();
    }
    setPlaying(true);
    if (!m_instant.isEmpty()) {
        m_instant.clear();
        emit currentInstantChanged();
    }
    if (!m_scope.isEmpty()) {
        m_scope.clear();
        emit scopeCameraIdChanged();
    }
}

void TimelineController::togglePlayPause() {
    if (!m_live)
        setPlaying(!m_playing);
}

void TimelineController::setPlaying(bool playing) {
    if (m_playing == playing)
        return;
    m_playing = playing;
    emit isPlayingChanged();
}

void TimelineController::setSpeed(double speed) {
    if (!speeds().contains(speed) || qFuzzyCompare(m_speed, speed))
        return;
    m_speed = speed;
    emit speedChanged();
}

bool TimelineController::stepSpeed(int direction) {
    const QList<double> all = speeds();
    const int next = all.indexOf(m_speed) + (direction < 0 ? -1 : 1);
    if (next < 0 || next >= all.size())
        return false;
    setSpeed(all.at(next));
    return true;
}

void TimelineController::reportVideo(const QObject* player, qint64 instantMs) {
    m_video.insert(player, {instantMs, monotonicMs()});
}

void TimelineController::forgetVideo(const QObject* player) {
    m_video.remove(player);
}

std::optional<qint64> TimelineController::videoInstant(qint64 maxAgeMs) const {
    const qint64 now = monotonicMs();
    std::optional<qint64> behind;
    for (const VideoReport& r : m_video) {
        if (now - r.atMs <= maxAgeMs && (!behind || r.instantMs < *behind))
            behind = r.instantMs;
    }
    return behind;
}
