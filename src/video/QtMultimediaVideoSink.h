// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "IVideoSink.h"
#include <QMediaPlayer>
#include <QPointer>
#include <QTimer>
#include <QVideoSink>
#include <QtQml/qqml.h>
#include <atomic>

class QtMultimediaVideoSink : public IVideoSink {
    Q_OBJECT
    QML_ELEMENT
    // How long an open stream may go without a decoded frame before
    // stalled() fires.
    Q_PROPERTY(int stallTimeoutMs READ stallTimeoutMs WRITE setStallTimeoutMs NOTIFY
                   stallTimeoutMsChanged)

  public:
    explicit QtMultimediaVideoSink(QObject* parent = nullptr);
    ~QtMultimediaVideoSink() override;

    void open(const QString& rtspUrl) override;
    void close() override;
    bool connected() const override;
    Q_INVOKABLE void setVideoOutput(QObject* videoSink) override;

    int stallTimeoutMs() const { return m_stallTimeoutMs; }
    void setStallTimeoutMs(int ms);

    // Opening a restream waits for the camera's next keyframe and for the
    // player to analyse the stream, several seconds together, so silence
    // only counts as a stall once the stream is open; until then the open
    // may take this long.
    static constexpr int kOpenTimeoutMs = 15000;
    static int silenceLimitMs(bool opened, int stallTimeoutMs) {
        return opened ? stallTimeoutMs : kOpenTimeoutMs;
    }
    // A failed open is retried soon, since the restream path may only just
    // be getting ready, and then less and less often.
    static constexpr int kFirstRetryMs = 100;
    static constexpr int kMaxRetryMs = 3000;
    static int retryDelayMs(int failures);

  signals:
    void stallTimeoutMsChanged();

  private:
    void play();
    void checkForStall(qint64 nowMs);
    void retryLater();
    void setOpened();
    void reportStall(const QString& reason);
    void setWatched(bool watched);
    static QTimer* stallWatchdog();

    QMediaPlayer m_player;
    QTimer m_reconnectTimer;
    QString m_lastUrl;
    QPointer<QVideoSink> m_videoSink;
    QMetaObject::Connection m_frameConnection;
    // Written from whichever thread delivers frames, read by the watchdog.
    std::atomic<qint64> m_lastFrameMs{0};
    // Set by open(), cleared by the first frame, which ends the live start's timing.
    std::atomic<bool> m_awaitingFirstFrame{false};
    bool m_stallReported = false;
    // The player has opened the stream since the last play().
    bool m_opened = false;
    // Failed opens since open() or the last frame.
    int m_failures = 0;
    int m_stallTimeoutMs = 5000;
};
