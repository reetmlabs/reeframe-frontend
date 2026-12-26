// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "RecordingDecoder.h"
#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QVideoSink>
#include <QtQml/qqmlregistration.h>

class RecordingModel;

// Shows a camera's recordings at the timeline's instant in a VideoOutput.
// Asks the site which recording covers the instant, plays it from there
// with RecordingDecoder, and goes on into the next recording at the end of
// each file. The view only binds the properties below.
class RecordingPlayback : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString cameraId READ cameraId WRITE setCameraId NOTIFY cameraIdChanged)
    Q_PROPERTY(QObject* videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
    // Recorded video is on screen: the timeline is not live and is scoped
    // to this camera or to none.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    // The timeline's instant, RFC 3339; a new one is a seek.
    Q_PROPERTY(QString instant READ instant WRITE setInstant NOTIFY instantChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    Q_PROPERTY(double rate READ rate WRITE setRate NOTIFY rateChanged)
    // idle, resolving, ready, gap (no recording at the instant) or error.
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    // The recording decodes on the GPU.
    Q_PROPERTY(bool hardware READ hardware NOTIFY hardwareChanged)

  public:
    explicit RecordingPlayback(QObject* parent = nullptr);
    ~RecordingPlayback() override;

    QString cameraId() const { return m_cameraId; }
    void setCameraId(const QString& id);
    QObject* videoSink() const { return m_sink; }
    void setVideoSink(QObject* sink);
    bool active() const { return m_active; }
    void setActive(bool active);
    QString instant() const { return m_instant; }
    void setInstant(const QString& instant);
    bool playing() const { return m_playing; }
    void setPlaying(bool playing);
    double rate() const { return m_rate; }
    void setRate(double rate);
    QString state() const { return m_state; }
    bool hardware() const { return m_hardware; }

    // The recordings to play; RecordingModel's QML instance unless set.
    void setRecordings(RecordingModel* recordings);
    // A recording that ends this many ms after it starts goes on into the
    // one covering that instant plus kNextStepMs.
    static constexpr qint64 kNextStepMs = 50;
    // Tries before a recording that keeps covering its own end counts as a gap.
    static constexpr int kMaxNextTries = 10;

  signals:
    void cameraIdChanged();
    void videoSinkChanged();
    void activeChanged();
    void instantChanged();
    void playingChanged();
    void rateChanged();
    void stateChanged();
    void hardwareChanged();

  private:
    void sync();
    void resolve(const QDateTime& at);
    void onResolved(const QString& cameraId, const QString& recordingId, const QString& streamUrl,
                    double offsetSecs, const QString& at);
    void onGap(const QString& cameraId, const QString& at);
    void onFailed(const QString& cameraId, const QString& at);
    void onEnded();
    void stopPlaying();
    void setState(const QString& state);
    void setHardware(bool hardware);

    RecordingModel* recordings();
    QPointer<RecordingModel> m_recordings;
    RecordingDecoder m_decoder;
    QPointer<QVideoSink> m_sink;
    QString m_cameraId;
    bool m_active = false;
    QString m_instant;
    bool m_playing = false;
    double m_rate = 1;
    QString m_state = QStringLiteral("idle");
    bool m_hardware = false;

    // The instant last asked for, as sent, to match its answer.
    QString m_requested;
    QString m_recordingId;
    QDateTime m_recordingStart;
    qint64 m_durationMs = 0;
    // Going on into the next recording, and how often it was asked.
    bool m_advancing = false;
    int m_nextTries = 0;
};
