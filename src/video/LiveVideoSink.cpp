// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "LiveVideoSink.h"
#include "LiveTiming.h"
#include "LiveViewLogging.h"
#include "RestreamAuth.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <algorithm>

namespace {

qint64 monotonicMs() {
    static QElapsedTimer clock = [] {
        QElapsedTimer t;
        t.start();
        return t;
    }();
    return clock.elapsed();
}

// One timer checks every open sink, rather than one timer per tile.
QList<LiveVideoSink*>& watchedSinks() {
    static QList<LiveVideoSink*> sinks;
    return sinks;
}

} // namespace

LiveVideoSink::LiveVideoSink(QObject* parent) : IVideoSink(parent) {
    m_reconnectTimer.setSingleShot(true);
    connect(&m_reconnectTimer, &QTimer::timeout, this, [this] {
        if (!m_lastUrl.isEmpty())
            play();
    });

    connect(&m_decoder, &LiveDecoder::opened, this, [this](bool hardware) {
        LiveTiming::markUrl(m_lastUrl, hardware ? QStringLiteral("rtsp opened, hardware decode")
                                                : QStringLiteral("rtsp opened, software decode"));
        setOpened(true);
    });
    connect(&m_decoder, &LiveDecoder::keyframe, this,
            [this] { LiveTiming::markUrl(m_lastUrl, QStringLiteral("keyframe")); });
    connect(&m_decoder, &LiveDecoder::frameReady, this, &LiveVideoSink::showFrame);
    connect(&m_decoder, &LiveDecoder::failed, this, [this](const QString& message) {
        LiveTiming::markUrl(m_lastUrl, QStringLiteral("rtsp error: %1").arg(message));
        setOpened(false);
        setShowing(false);
        emit streamError(message);
        if (!m_lastUrl.isEmpty()) {
            reportStall(message);
            retryLater();
        }
    });
}

LiveVideoSink::~LiveVideoSink() {
    setWatched(false);
}

void LiveVideoSink::setVideoOutput(QObject* videoSink) {
    m_videoSink = qobject_cast<QVideoSink*>(videoSink);
    m_lastFrameMs = monotonicMs();
}

void LiveVideoSink::showFrame() {
    const QVideoFrame frame = m_decoder.takeFrame();
    if (!frame.isValid())
        return;
    m_lastFrameMs = monotonicMs();
    if (m_videoSink)
        m_videoSink->setVideoFrame(frame);
    setShowing(true);
    if (m_awaitingFirstFrame) {
        m_awaitingFirstFrame = false;
        LiveTiming::finishUrl(m_lastUrl, QStringLiteral("first frame"));
        m_failures = 0;
    }
}

void LiveVideoSink::open(const QString& rtspUrl) {
    m_lastUrl = rtspUrl;
    m_stallReported = false;
    m_failures = 0;
    m_awaitingFirstFrame = true;
    m_lastFrameMs = monotonicMs();
    setWatched(true);
    play();
}

// Internal retries of the same URL go through here so they don't reset the
// stall clock that open() starts. The restream login goes to the decoder
// next to the URL, so no URL, logged or not, holds it.
void LiveVideoSink::play() {
    m_reconnectTimer.stop();
    setOpened(false);
    setShowing(false);
    LiveTiming::markUrl(m_lastUrl, QStringLiteral("rtsp open"));
    const RestreamAuth::Login login = RestreamAuth::loginFor(m_lastUrl);
    m_decoder.start(QUrl(m_lastUrl), login.username, login.password, login.fingerprint);
}

void LiveVideoSink::close() {
    setWatched(false);
    m_reconnectTimer.stop();
    m_lastUrl.clear();
    m_awaitingFirstFrame = false;
    m_decoder.stop();
    setOpened(false);
    setShowing(false);
    // The next camera on this tile must not start from this one's picture.
    if (m_videoSink)
        m_videoSink->setVideoFrame(QVideoFrame{});
}

void LiveVideoSink::setStallTimeoutMs(int ms) {
    if (m_stallTimeoutMs == ms)
        return;
    m_stallTimeoutMs = ms;
    emit stallTimeoutMsChanged();
}

void LiveVideoSink::checkForStall(qint64 nowMs) {
    // Without a video output the frames have nowhere to go, so their
    // absence says nothing about the stream.
    if (m_stallReported || m_lastUrl.isEmpty() || !m_videoSink)
        return;
    const qint64 silentMs = nowMs - m_lastFrameMs;
    if (silentMs > silenceLimitMs(m_opened, m_stallTimeoutMs))
        reportStall(QStringLiteral("no frames for %1 ms").arg(silentMs));
}

int LiveVideoSink::retryDelayMs(int failures) {
    int delay = kFirstRetryMs;
    for (int i = 1; i < failures && delay < kMaxRetryMs; ++i)
        delay *= 2;
    return std::min(delay, kMaxRetryMs);
}

void LiveVideoSink::retryLater() {
    ++m_failures;
    m_reconnectTimer.start(retryDelayMs(m_failures));
}

// Silence counts from the open, not from the play() that started it.
void LiveVideoSink::setOpened(bool opened) {
    if (m_opened == opened)
        return;
    m_opened = opened;
    if (opened)
        m_lastFrameMs = monotonicMs();
}

void LiveVideoSink::setShowing(bool showing) {
    if (m_showing == showing)
        return;
    m_showing = showing;
    emit connectedChanged();
}

void LiveVideoSink::reportStall(const QString& reason) {
    if (m_stallReported)
        return;
    m_stallReported = true;
    qCDebug(lcLiveView) << "stream stalled:" << m_lastUrl << "-" << reason;
    emit stalled();
}

QTimer* LiveVideoSink::stallWatchdog() {
    static QPointer<QTimer> timer;
    if (!timer) {
        timer = new QTimer(QCoreApplication::instance());
        timer->setInterval(1000);
        QObject::connect(timer, &QTimer::timeout, timer, [] {
            const qint64 now = monotonicMs();
            // Copied and rechecked, since a stalled() handler may close or
            // destroy other sinks mid-loop.
            for (auto* sink : QList(watchedSinks())) {
                if (watchedSinks().contains(sink))
                    sink->checkForStall(now);
            }
        });
    }
    return timer;
}

void LiveVideoSink::setWatched(bool watched) {
    auto& sinks = watchedSinks();
    if (watched) {
        if (sinks.contains(this))
            return;
        sinks.append(this);
        stallWatchdog()->start();
    } else if (sinks.removeOne(this) && sinks.isEmpty()) {
        stallWatchdog()->stop();
    }
}
