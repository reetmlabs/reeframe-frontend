// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "LiveVideoSink.h"
#include "LiveTiming.h"
#include "LiveViewLogging.h"
#include "BackendClient.h"
#include "LivePackets.h"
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

    m_webRtcTimer.setSingleShot(true);
    m_webRtcTimer.setInterval(LiveTransport::kConnectTimeoutMs);
    connect(&m_webRtcTimer, &QTimer::timeout, this, [this] {
        webRtcFailed(QStringLiteral("webrtc: no picture within %1 ms")
                         .arg(LiveTransport::kConnectTimeoutMs));
    });
    connect(&m_session, &LiveSession::failed, this, &LiveVideoSink::webRtcFailed);
    connect(&m_session, &LiveSession::connected, this,
            [this] { LiveTiming::markUrl(m_lastUrl, QStringLiteral("webrtc connected")); });

    connect(&m_decoder, &LiveDecoder::opened, this, [this](bool hardware) {
        const QString via = m_policy.current() == LiveTransport::Policy::Use::WebRtc
                                ? QStringLiteral("webrtc") : QStringLiteral("rtsp");
        LiveTiming::markUrl(m_lastUrl, via + (hardware ? QStringLiteral(" opened, hardware decode")
                                                       : QStringLiteral(" opened, software decode")));
        setOpened(true);
    });
    connect(&m_decoder, &LiveDecoder::keyframe, this,
            [this] { LiveTiming::markUrl(m_lastUrl, QStringLiteral("keyframe")); });
    connect(&m_decoder, &LiveDecoder::frameReady, this, &LiveVideoSink::showFrame);
    connect(&m_decoder, &LiveDecoder::failed, this, [this](const QString& message) {
        if (m_policy.current() == LiveTransport::Policy::Use::WebRtc) {
            webRtcFailed(message);
            return;
        }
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
    m_webRtcTimer.stop();
    if (m_awaitingFirstFrame) {
        m_awaitingFirstFrame = false;
        LiveTiming::finishUrl(m_lastUrl, QStringLiteral("first frame"));
        m_failures = 0;
    }
}

void LiveVideoSink::open(const QString& rtspUrl) {
    // The same camera on a WebRTC session that runs keeps the session: for
    // its other stream the backend switches at that stream's next keyframe.
    const LiveSession::Stream stream = LiveSession::streamFor(rtspUrl);
    if (m_policy.current() == LiveTransport::Policy::Use::WebRtc && m_session.running() &&
        m_session.client() == RestreamAuth::clientFor(rtspUrl) &&
        m_session.stream().camera == stream.camera) {
        m_lastUrl = rtspUrl;
        if (m_session.stream().quality != stream.quality) {
            LiveTiming::markUrl(rtspUrl, QStringLiteral("webrtc quality %1").arg(stream.quality));
            m_session.setQuality(stream.quality);
        }
        return;
    }
    m_lastUrl = rtspUrl;
    m_stallReported = false;
    m_failures = 0;
    m_awaitingFirstFrame = true;
    m_lastFrameMs = monotonicMs();
    // Each open tries WebRTC again, as the stream's site says.
    BackendClient* client = RestreamAuth::clientFor(rtspUrl);
    m_policy.start(client ? client->liveVideo() : LiveTransport::Mode::Rtsp, client != nullptr);
    m_webRtcNotOffered = false;
    m_isOpen = true;
    emit transportChanged();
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
    if (m_policy.current() == LiveTransport::Policy::Use::WebRtc) {
        playWebRtc();
        return;
    }
    LiveTiming::markUrl(m_lastUrl, QStringLiteral("rtsp open"));
    const RestreamAuth::Login login = RestreamAuth::loginFor(m_lastUrl);
    m_decoder.start(QUrl(m_lastUrl), login.username, login.password, login.fingerprint);
}

void LiveVideoSink::playWebRtc() {
    LiveTiming::markUrl(m_lastUrl, QStringLiteral("webrtc offer"));
    auto packets = std::make_shared<LivePackets>();
    m_decoder.start(packets);
    m_webRtcTimer.start();
    m_session.start(RestreamAuth::clientFor(m_lastUrl), LiveSession::streamFor(m_lastUrl), packets);
}

// WebRTC failed or brought no picture in time: the restream takes over for
// the rest of this open, unless the site wants WebRTC only.
void LiveVideoSink::webRtcFailed(const QString& message, bool notOffered) {
    if (m_policy.current() != LiveTransport::Policy::Use::WebRtc || m_lastUrl.isEmpty())
        return;
    m_webRtcNotOffered = notOffered;
    LiveTiming::markUrl(m_lastUrl, QStringLiteral("webrtc error: %1").arg(message));
    stopStream();
    setOpened(false);
    setShowing(false);
    if (m_policy.webRtcFailed() == LiveTransport::Policy::Use::Rtsp) {
        emit transportChanged();
        play();
        return;
    }
    emit streamError(message);
    reportStall(message);
    retryLater();
}

void LiveVideoSink::stopStream() {
    m_webRtcTimer.stop();
    m_decoder.stop();
    m_session.stop();
}

QString LiveVideoSink::transport() const {
    if (!m_isOpen)
        return {};
    return m_policy.current() == LiveTransport::Policy::Use::WebRtc ? QStringLiteral("webrtc")
                                                                    : QStringLiteral("rtsp");
}

QString LiveVideoSink::transportNote() const {
    if (!m_isOpen || !m_policy.fellBack())
        return {};
    return m_webRtcNotOffered ? tr("This site doesn't offer WebRTC yet, so this camera plays over RTSP")
                              : tr("WebRTC didn't connect, so this camera plays over RTSP");
}

void LiveVideoSink::close() {
    setWatched(false);
    m_reconnectTimer.stop();
    m_lastUrl.clear();
    m_awaitingFirstFrame = false;
    stopStream();
    if (m_isOpen) {
        m_isOpen = false;
        emit transportChanged();
    }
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
