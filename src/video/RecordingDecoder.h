// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QIODevice>
#include <QObject>
#include <QVideoFrame>
#include <functional>
#include <memory>

class RecordingDecoderRun;

// Plays one recorded MP4 file with FFmpeg on a worker thread: seeks to a
// position, shows frames at their own pace times the playback rate, and
// holds the last frame when paused or at the end.
//
// Decoding runs on the GPU through VA-API when it can. When the decoder
// reports an error (a VA-API surface that fails to sync, for example), the
// decoder is opened again at the position last shown; when that happens a
// second time in the same file, the file goes on in software. At 4x and
// faster it decodes in software too: copying every GPU frame back to memory
// is slower there than decoding on the processor. A position past the end of
// the file shows its last frame.
//
// Signals arrive on the thread that owns the decoder. stop() and the
// destructor return at once; the worker finishes on its own.
class RecordingDecoder : public QObject {
    Q_OBJECT
  public:
    // Makes the file's reader. Called on the worker thread, which opens it,
    // reads it and deletes it there.
    using Source = std::function<std::unique_ptr<QIODevice>()>;

    explicit RecordingDecoder(QObject* parent = nullptr);
    ~RecordingDecoder() override;

    // Stops any file already playing, then opens source at startMs.
    void open(Source source, qint64 startMs, bool playing, double rate);
    void seek(qint64 ms);
    void setPlaying(bool playing);
    void setRate(double rate);
    void stop();
    bool running() const { return m_run != nullptr; }

    // The newest frame since the last frameReady(); older ones are dropped.
    QVideoFrame takeFrame();
    // The media time of the frame takeFrame() last returned.
    qint64 positionMs() const { return m_positionMs; }

    // Decoder errors after which a file goes on in software.
    static constexpr int kErrorsBeforeSoftware = 2;
    // Playback rates from which a file decodes in software.
    static constexpr double kSoftwareFromRate = 4;
    // Whether to decode on the GPU, given that it can decode the file.
    static bool usesGpu(int errors, double rate) {
        return errors < kErrorsBeforeSoftware && rate < kSoftwareFromRate;
    }
    // Test hook: the next n decoded frames count as decoder errors.
    static void failNextFramesForTest(int n);

  signals:
    // The file is open: its media length, and whether it decodes on the GPU.
    void opened(qint64 durationMs, bool hardware);
    void frameReady();
    // The decoder failed and was opened again at the last position, on the
    // GPU when hardware is true.
    void recovered(bool hardware);
    // The rate crossed kSoftwareFromRate and the decoder was opened again at
    // the last position, on the GPU when hardware is true.
    void switched(bool hardware);
    // The last frame of the file is showing.
    void ended();
    // Opening or reading failed. The decoder has stopped.
    void failed(const QString& message);

  private:
    std::shared_ptr<RecordingDecoderRun> m_run;
    qint64 m_positionMs = 0;
};
