// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QHash>
#include <QObject>
#include <optional>
#include <QString>
#include <QtQml/qqmlregistration.h>

// The moment in time the whole app is looking at. Tiles and the enlarged
// camera read it to choose live video or a recording; the timeline bar is
// the control that changes it.
class TimelineController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool isLive READ isLive NOTIFY isLiveChanged)
    // RFC 3339 instant, only meaningful while not live.
    Q_PROPERTY(QString currentInstant READ currentInstant NOTIFY currentInstantChanged)
    // Only meaningful while not live.
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY isPlayingChanged)
    // Empty: every camera follows playback. Otherwise only that camera does
    // and every other tile stays live.
    Q_PROPERTY(QString scopeCameraId READ scopeCameraId NOTIFY scopeCameraIdChanged)
    // Playback rate, one of speeds().
    Q_PROPERTY(double speed READ speed NOTIFY speedChanged)

  public:
    static TimelineController* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<TimelineController>::get();
    }
    // No default argument: QML must take the instance from create().
    explicit TimelineController(QObject* parent) : QObject(parent) {}

    static QList<double> speeds() { return {0.25, 0.5, 1, 2, 4, 8, 16}; }

    bool isLive() const { return m_live; }
    QString currentInstant() const { return m_instant; }
    bool isPlaying() const { return m_playing; }
    QString scopeCameraId() const { return m_scope; }
    double speed() const { return m_speed; }

    Q_INVOKABLE void seekTo(const QString& instant, const QString& cameraId = {});
    // Like seekTo() but keeps playing or paused as it was.
    void seekKeepingState(const QString& instant, const QString& cameraId);
    Q_INVOKABLE void goLive();
    Q_INVOKABLE void togglePlayPause();
    void setPlaying(bool playing);
    Q_INVOKABLE void setSpeed(double speed);
    // One step along speeds(); returns false at either end.
    bool stepSpeed(int direction);

    // Recorded video on screen: each player reports the instant (ms since
    // the epoch) of every frame it shows, and forgets itself when it stops.
    // A seek or going live drops every report.
    void reportVideo(const QObject* player, qint64 instantMs);
    void forgetVideo(const QObject* player);
    // The instant of the video furthest behind among reports newer than
    // maxAgeMs, so the playhead never runs ahead of a picture. None when no
    // video is showing.
    static constexpr qint64 kVideoFreshMs = 1500;
    std::optional<qint64> videoInstant(qint64 maxAgeMs = kVideoFreshMs) const;

  signals:
    void isLiveChanged();
    void currentInstantChanged();
    void isPlayingChanged();
    void scopeCameraIdChanged();
    void speedChanged();

  private:
    bool m_live = true;
    QString m_instant;
    bool m_playing = true;
    QString m_scope;
    double m_speed = 1;
    struct VideoReport {
        qint64 instantMs;
        qint64 atMs; // monotonic time of the report
    };
    QHash<const QObject*, VideoReport> m_video;
};
