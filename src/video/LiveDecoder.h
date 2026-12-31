// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QByteArray>
#include <QList>
#include <QObject>
#include <QUrl>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <functional>
#include <memory>
#include <utility>

class LiveDecoderRun;
class LivePackets;

// Decodes the video of a live stream with FFmpeg on a worker thread, from a
// restream or from a WebRTC session's access units. Built for restreams: RTSP over TCP only, no buffering and almost no stream
// analysis, so the first frame shows as soon as it is decoded. Frames are
// shown as they arrive, without pacing. Decoding runs on the GPU through
// VA-API where Qt's FFmpeg and the system support it, else in software;
// REEFRAME_HW_DECODE=0 forces software.
//
// Signals arrive on the thread that owns the decoder. stop() and the
// destructor return at once; the worker finishes on its own.
class LiveDecoder : public QObject {
    Q_OBJECT
  public:
    explicit LiveDecoder(QObject* parent = nullptr);
    ~LiveDecoder() override;

    // Stops any stream already running and opens url, signing in with
    // username and password when given. The login is added only to the
    // address handed to FFmpeg, and that copy is wiped once it is open.
    // An rtsps:// url plays only from a server showing the certificate with
    // fingerprint, through a PinnedTlsTunnel; without one it isn't played.
    void start(const QUrl& url, const QString& username = {}, const QString& password = {},
               const QString& fingerprint = {});
    // Stops any stream already running and decodes the H.264 or H.265
    // access units a WebRTC session puts into packets, until it closes them.
    void start(std::shared_ptr<LivePackets> packets);
    void stop();
    bool running() const { return m_run != nullptr; }

    // The newest decoded frame since the last frameReady(); older ones are
    // dropped, so a busy UI thread never falls behind.
    QVideoFrame takeFrame();

    // The address FFmpeg opens: url with the login as its user info.
    static QByteArray openAddress(const QUrl& url, const QString& username, const QString& password);
    // FFmpeg options start() opens url with.
    static QList<std::pair<QByteArray, QByteArray>> openOptions(const QUrl& url);
    // The Qt pixel format of an FFmpeg one (AVPixelFormat), or
    // Format_Invalid when frames of that format are converted first.
    static QVideoFrameFormat::PixelFormat pixelFormatFor(int avPixelFormat);
    // Stops every running stream and waits up to waitMs for their workers.
    // Runs on its own when the application object is destroyed.
    static void stopAll(int waitMs);

  signals:
    // The stream is open and its video is being read, decoded on the GPU
    // (VA-API) when hardware is true.
    void opened(bool hardware);
    // The first keyframe arrived; decoding starts from it.
    void keyframe();
    void frameReady();
    // Opening or reading failed. The decoder has stopped.
    void failed(const QString& message);

  private:
    std::shared_ptr<LiveDecoderRun> attachRun();
    static void runWorker(std::shared_ptr<LiveDecoderRun> run,
                          std::function<void(LiveDecoderRun*)> work);

    std::shared_ptr<LiveDecoderRun> m_run;
    // Counts runs: a stopped run's queued signals carry its number, which a
    // new run allocated at the same address doesn't share.
    quint64 m_runNumber = 0;
};
