// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "RecordingPlayback.h"
#include "QmlInstance.h"
#include "RecordingModel.h"
#include "TimelineController.h"
#include <QTimeZone>
#include <cmath>

RecordingPlayback::RecordingPlayback(QObject* parent) : QObject(parent) {
    connect(&m_decoder, &RecordingDecoder::opened, this, [this](qint64 durationMs, bool hw) {
        m_durationMs = durationMs;
        setHardware(hw);
    });
    connect(&m_decoder, &RecordingDecoder::recovered, this, &RecordingPlayback::setHardware);
    connect(&m_decoder, &RecordingDecoder::switched, this, &RecordingPlayback::setHardware);
    connect(&m_decoder, &RecordingDecoder::frameReady, this, [this] {
        const QVideoFrame frame = m_decoder.takeFrame();
        if (m_sink && frame.isValid())
            m_sink->setVideoFrame(frame);
        if (frame.isValid())
            reportFrame();
    });
    connect(&m_decoder, &RecordingDecoder::ended, this, &RecordingPlayback::onEnded);
    connect(&m_decoder, &RecordingDecoder::failed, this, [this] {
        m_recordingId.clear();
        setState(QStringLiteral("error"));
    });
}

RecordingPlayback::~RecordingPlayback() {
    if (m_timeline)
        m_timeline->forgetVideo(this);
}

void RecordingPlayback::setTimeline(TimelineController* timeline) {
    if (m_timeline)
        m_timeline->forgetVideo(this);
    m_timeline = timeline;
}

TimelineController* RecordingPlayback::timeline() {
    if (!m_timeline)
        m_timeline = QmlInstance<TimelineController>::find();
    return m_timeline;
}

void RecordingPlayback::reportFrame() {
    if (!m_active || !m_recordingStart.isValid() || !timeline())
        return;
    const qint64 at = m_recordingStart.toMSecsSinceEpoch() + m_decoder.positionMs();
    if (m_syncTo >= 0) {
        if (qAbs(at - m_syncTo) > kSyncWindowMs)
            return;
        m_syncTo = -1;
    }
    m_timeline->reportVideo(this, at);
}

void RecordingPlayback::setRecordings(RecordingModel* recordings) {
    if (m_recordings == recordings)
        return;
    if (m_recordings)
        disconnect(m_recordings, nullptr, this, nullptr);
    m_recordings = recordings;
    if (!recordings)
        return;
    connect(recordings, &RecordingModel::playbackResolved, this, &RecordingPlayback::onResolved);
    connect(recordings, &RecordingModel::playbackGap, this,
            [this](const QString& cameraId, const QString&, const QString&, const QString& at) {
                onGap(cameraId, at);
            });
    connect(recordings, &RecordingModel::playbackFailed, this,
            [this](const QString& cameraId, const QString&, const QString& at) {
                onFailed(cameraId, at);
            });
}

RecordingModel* RecordingPlayback::recordings() {
    if (!m_recordings)
        setRecordings(QmlInstance<RecordingModel>::find());
    return m_recordings;
}

void RecordingPlayback::setCameraId(const QString& id) {
    if (m_cameraId == id)
        return;
    m_cameraId = id;
    emit cameraIdChanged();
    stopPlaying();
    sync();
}

void RecordingPlayback::setVideoSink(QObject* sink) {
    auto* videoSink = qobject_cast<QVideoSink*>(sink);
    if (m_sink == videoSink)
        return;
    m_sink = videoSink;
    emit videoSinkChanged();
}

void RecordingPlayback::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    sync();
}

void RecordingPlayback::setInstant(const QString& instant) {
    if (m_instant == instant)
        return;
    m_instant = instant;
    emit instantChanged();
    sync();
}

void RecordingPlayback::setPlaying(bool playing) {
    if (m_playing == playing)
        return;
    m_playing = playing;
    emit playingChanged();
    m_decoder.setPlaying(playing);
}

void RecordingPlayback::setRate(double rate) {
    if (qFuzzyCompare(m_rate, rate))
        return;
    m_rate = rate;
    emit rateChanged();
    m_decoder.setRate(rate);
}

void RecordingPlayback::sync() {
    if (!m_active || m_cameraId.isEmpty() || m_instant.isEmpty()) {
        stopPlaying();
        setState(QStringLiteral("idle"));
        return;
    }
    m_advancing = false;
    resolve(QDateTime::fromString(m_instant, Qt::ISODateWithMs));
}

void RecordingPlayback::resolve(const QDateTime& at) {
    m_syncTo = at.isValid() ? at.toMSecsSinceEpoch() : -1;
    // Until its first frame the picture is due at the instant asked: hold the
    // playhead there rather than let it run on.
    if (m_syncTo >= 0 && m_active && timeline())
        m_timeline->reportVideo(this, m_syncTo);
    if (!at.isValid() || !recordings()) {
        setState(QStringLiteral("error"));
        return;
    }
    m_requested = m_advancing ? at.toUTC().toString(Qt::ISODateWithMs) : m_instant;
    if (!m_advancing)
        setState(QStringLiteral("resolving"));
    m_recordings->resolvePlayback(m_cameraId, m_requested);
}

void RecordingPlayback::onResolved(const QString& cameraId, const QString& recordingId,
                                   const QString& streamUrl, double offsetSecs,
                                   const QString& at) {
    if (cameraId != m_cameraId || at != m_requested || !m_active)
        return;
    const qint64 offsetMs = std::llround(offsetSecs * 1000);
    const QDateTime asked = QDateTime::fromString(at, Qt::ISODateWithMs);
    if (m_advancing && recordingId == m_recordingId) {
        // The site still says this recording covers its own end (its times
        // run past the file): look a little later.
        if (++m_nextTries > kMaxNextTries) {
            m_advancing = false;
            setState(QStringLiteral("gap"));
            return;
        }
        resolve(asked.addMSecs(1000));
        return;
    }
    setState(QStringLiteral("ready"));
    if (recordingId == m_recordingId && m_decoder.running()) {
        // The decoder keeps the position inside the file.
        m_decoder.seek(offsetMs);
        return;
    }
    const RecordingDecoder::Source source =
        m_sourceForTest ? m_sourceForTest : m_recordings->recordingSource(streamUrl, m_cameraId);
    if (!source) {
        setState(QStringLiteral("error"));
        return;
    }
    m_advancing = false;
    m_recordingId = recordingId;
    m_recordingStart = asked.addMSecs(-offsetMs);
    m_durationMs = 0;
    m_decoder.open(source, offsetMs, m_playing, m_rate);
}

void RecordingPlayback::onGap(const QString& cameraId, const QString& at) {
    if (cameraId != m_cameraId || at != m_requested)
        return;
    m_advancing = false;
    setState(QStringLiteral("gap"));
}

void RecordingPlayback::onFailed(const QString& cameraId, const QString& at) {
    if (cameraId != m_cameraId || at != m_requested)
        return;
    m_advancing = false;
    setState(QStringLiteral("error"));
}

void RecordingPlayback::onEnded() {
    // A paused seek to the end just shows the last frame.
    if (!m_playing || !m_active || m_durationMs <= 0 || !m_recordingStart.isValid())
        return;
    m_advancing = true;
    m_nextTries = 0;
    resolve(m_recordingStart.addMSecs(m_durationMs + kNextStepMs));
}

void RecordingPlayback::stopPlaying() {
    m_decoder.stop();
    if (m_timeline)
        m_timeline->forgetVideo(this);
    m_recordingId.clear();
    m_requested.clear();
    m_advancing = false;
    m_durationMs = 0;
}

void RecordingPlayback::setState(const QString& state) {
    if (m_state == state)
        return;
    m_state = state;
    // A gap, an error or idle shows no picture to follow.
    if (state != QLatin1String("ready") && state != QLatin1String("resolving") && m_timeline)
        m_timeline->forgetVideo(this);
    emit stateChanged();
}

void RecordingPlayback::setHardware(bool hardware) {
    if (m_hardware == hardware)
        return;
    m_hardware = hardware;
    emit hardwareChanged();
}
