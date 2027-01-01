// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "IVideoSink.h"
#include "LiveDecoder.h"
#include "LiveTransport.h"
#include "LiveSession.h"
#include <QPointer>
#include <QTimer>
#include <QVideoSink>
#include <QtQml/qqml.h>

// Shows a live stream in a VideoOutput: decodes it with LiveDecoder, retries
// a failed open, and reports a stream that stops delivering frames. Given a
// restream URL, it plays the camera over WebRTC (a live session on the
// stream's site, shared with the site's other tiles; see LiveSessions) or
// the restream itself, as that site's "Live video" setting says; see
// LiveTransport for when WebRTC gives way to the restream.
class LiveVideoSink : public IVideoSink {
    Q_OBJECT
    QML_ELEMENT
    // How long an open stream may go without a decoded frame before
    // stalled() fires.
    Q_PROPERTY(int stallTimeoutMs READ stallTimeoutMs WRITE setStallTimeoutMs NOTIFY
                   stallTimeoutMsChanged)
    // "webrtc" or "rtsp": what the stream plays over now; empty when closed.
    Q_PROPERTY(QString transport READ transport NOTIFY transportChanged)
    // Set when WebRTC didn't connect and the restream plays instead.
    Q_PROPERTY(QString transportNote READ transportNote NOTIFY transportChanged)

  public:
    explicit LiveVideoSink(QObject* parent = nullptr);
    ~LiveVideoSink() override;

    void open(const QString& rtspUrl) override;
    void close() override;
    // True from the first frame after an open until the stream fails or closes.
    bool connected() const override { return m_showing; }
    // The frame on screen, for a snapshot; invalid before the first frame.
    QVideoFrame lastFrame() const { return m_videoSink ? m_videoSink->videoFrame() : QVideoFrame{}; }
    Q_INVOKABLE void setVideoOutput(QObject* videoSink) override;

    QString transport() const;
    QString transportNote() const;

    int stallTimeoutMs() const { return m_stallTimeoutMs; }
    void setStallTimeoutMs(int ms);

    // The restream may hold its answer until the camera's stream is ready,
    // and the first frame waits for a keyframe, so silence only counts as a
    // stall once the stream is open; until then the open may take this long.
    static constexpr int kOpenTimeoutMs = 15000;
    static int silenceLimitMs(bool opened, int stallTimeoutMs) {
        return opened ? stallTimeoutMs : kOpenTimeoutMs;
    }
    // A failed open is retried soon, then less and less often.
    static constexpr int kFirstRetryMs = 100;
    static constexpr int kMaxRetryMs = 3000;
    static int retryDelayMs(int failures);

  signals:
    void stallTimeoutMsChanged();
    void transportChanged();

  private:
    void play();
    void playWebRtc();
    void webRtcFailed(const QString& message, bool notOffered = false);
    void leaseFailed(const QString& message, bool notOffered, bool dropped);
    void stopStream();
    void showFrame();
    void checkForStall(qint64 nowMs);
    void retryLater();
    void setOpened(bool opened);
    void setShowing(bool showing);
    void reportStall(const QString& reason);
    void setWatched(bool watched);
    static QTimer* stallWatchdog();

    LiveDecoder m_decoder;
    // This tile's mid on its site's shared live session.
    std::unique_ptr<LiveLease> m_lease;
    LiveTransport::Policy m_policy;
    QTimer m_webRtcTimer;
    bool m_isOpen = false;
    // The site said it has no WebRTC for the stream, rather than WebRTC
    // failing to connect.
    bool m_webRtcNotOffered = false;
    QTimer m_reconnectTimer;
    QString m_lastUrl;
    QPointer<QVideoSink> m_videoSink;
    qint64 m_lastFrameMs = 0;
    // Set by open(), cleared by the first frame, which ends the live start's timing.
    bool m_awaitingFirstFrame = false;
    bool m_stallReported = false;
    // The stream has opened since the last play().
    bool m_opened = false;
    // A frame has been shown since the last play().
    bool m_showing = false;
    // Failed opens since open() or the last frame.
    int m_failures = 0;
    int m_stallTimeoutMs = 5000;
};
