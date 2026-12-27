// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "RecordingDecoder.h"
#include "FfmpegVideo.h"
#include <QCoreApplication>
#include <QMutex>
#include <QMutexLocker>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <set>
#include <thread>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
}

using namespace FfmpegVideo;
using Clock = std::chrono::steady_clock;

// One file being played. Shared by the decoder and its worker thread, so
// the worker can finish after the decoder is gone.
class RecordingDecoderRun : public QObject {
    Q_OBJECT
  public:
    // What the decoder asks of the worker, guarded by mutex.
    std::mutex mutex;
    std::condition_variable wake;
    bool stop = false;
    bool playing = false;
    double rate = 1;
    std::optional<qint64> seekTo;
    // Counts play and rate changes, so the worker notices each one.
    int changes = 0;

    void offer(QVideoFrame frame, qint64 ms) {
        bool notify = false;
        {
            QMutexLocker lock(&m_frameMutex);
            m_latest = std::move(frame);
            m_latestMs = ms;
            notify = !m_pending;
            m_pending = true;
        }
        if (notify)
            emit frameReady();
    }
    QVideoFrame take(qint64* ms) {
        QMutexLocker lock(&m_frameMutex);
        m_pending = false;
        *ms = m_latestMs;
        return std::exchange(m_latest, QVideoFrame{});
    }

  signals:
    void opened(qint64 durationMs, bool hardware);
    void frameReady();
    void recovered(bool hardware);
    void switched(bool hardware);
    void ended();
    void failed(const QString& message);

  private:
    QMutex m_frameMutex;
    QVideoFrame m_latest;
    qint64 m_latestMs = 0;
    bool m_pending = false;
};

namespace {

std::atomic<int> g_failFrames{0};

struct Workers {
    std::mutex mutex;
    std::condition_variable idle;
    std::set<std::shared_ptr<RecordingDecoderRun>> runs;
};
Workers& workers() {
    static Workers w;
    return w;
}

// Big reads, since each one is a ranged request to the site.
constexpr int kReadBuffer = 512 * 1024;

int readDevice(void* opaque, uint8_t* buf, int size) {
    const qint64 n = static_cast<QIODevice*>(opaque)->read(reinterpret_cast<char*>(buf), size);
    if (n == 0)
        return AVERROR_EOF;
    return n < 0 ? AVERROR(EIO) : int(n);
}

int64_t seekDevice(void* opaque, int64_t offset, int whence) {
    auto* device = static_cast<QIODevice*>(opaque);
    if (whence & AVSEEK_SIZE)
        return device->size();
    qint64 pos = offset;
    switch (whence & ~AVSEEK_FORCE) {
    case SEEK_CUR: pos = device->pos() + offset; break;
    case SEEK_END: pos = device->size() + offset; break;
    default: break;
    }
    return device->seek(pos) ? pos : -1;
}

int interrupted(void* opaque) {
    auto* run = static_cast<RecordingDecoderRun*>(opaque);
    std::lock_guard lock(run->mutex);
    return run->stop ? 1 : 0;
}

struct Decoding {
    AVIOContext* io = nullptr;
    AVFormatContext* format = nullptr;
    AVCodecContext* codec = nullptr;
    AVPacket* packet = nullptr;
    AVFrame* frame = nullptr;
    AVFrame* downloaded = nullptr;
    // The newest frame decoded but not shown since a seek.
    AVFrame* skipped = nullptr;
    ~Decoding() {
        av_frame_free(&skipped);
        av_frame_free(&downloaded);
        av_frame_free(&frame);
        av_packet_free(&packet);
        avcodec_free_context(&codec);
        avformat_close_input(&format);
        if (io)
            av_freep(&io->buffer);
        avio_context_free(&io);
    }
};

void play(RecordingDecoderRun* run, const RecordingDecoder::Source& source, qint64 startMs) {
    std::unique_ptr<QIODevice> device = source ? source() : nullptr;
    if (!device || !device->open(QIODevice::ReadOnly)) {
        emit run->failed(QStringLiteral("the recording can't be read"));
        return;
    }

    Decoding d;
    auto* buffer = static_cast<unsigned char*>(av_malloc(kReadBuffer));
    d.io = avio_alloc_context(buffer, kReadBuffer, 0, device.get(), &readDevice, nullptr,
                              &seekDevice);
    d.format = avformat_alloc_context();
    d.format->pb = d.io;
    d.format->flags |= AVFMT_FLAG_CUSTOM_IO;
    d.format->interrupt_callback = {&interrupted, run};
    int err = avformat_open_input(&d.format, nullptr, nullptr, nullptr);
    if (err < 0 || (err = avformat_find_stream_info(d.format, nullptr)) < 0) {
        emit run->failed(QStringLiteral("open: %1").arg(errorText(err)));
        return;
    }
    const int video = av_find_best_stream(d.format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (video < 0) {
        emit run->failed(QStringLiteral("no video in the recording"));
        return;
    }
    for (unsigned i = 0; i < d.format->nb_streams; ++i) {
        if (int(i) != video)
            d.format->streams[i]->discard = AVDISCARD_ALL;
    }
    const AVStream* stream = d.format->streams[video];
    const AVRational tb = stream->time_base;
    const AVRational ms = {1, 1000};
    const int64_t firstPts = stream->start_time != AV_NOPTS_VALUE ? stream->start_time : 0;
    const qint64 durationMs = stream->duration > 0
        ? av_rescale_q(stream->duration, tb, ms)
        : (d.format->duration > 0 ? d.format->duration / 1000 : 0);
    const qint64 frameMs = stream->avg_frame_rate.num > 0
        ? qMax<qint64>(1, av_rescale_q(1, av_inv_q(stream->avg_frame_rate), ms))
        : 40;
    // A seek never lands past the file's end; one at the end shows the last
    // frame (see the end of the file below).
    const qint64 lastMs = qMax<qint64>(0, durationMs - 1);
    const auto clampMs = [lastMs](qint64 t) { return std::clamp<qint64>(t, 0, lastMs); };

    const AVCodecParameters* params = stream->codecpar;
    const AVCodec* codec = avcodec_find_decoder(params->codec_id);
    if (!codec) {
        emit run->failed(
            QStringLiteral("no decoder for %1").arg(avcodec_get_name(params->codec_id)));
        return;
    }
    double startRate = 1;
    {
        std::lock_guard lock(run->mutex);
        startRate = run->rate > 0 ? run->rate : 1;
    }
    const bool gpuAvailable = vaapiDevice() && decodesOnVaapi(codec);
    // False once the GPU decoder failed to open for this file.
    bool gpuOpens = true;
    const bool gpu = gpuAvailable && RecordingDecoder::usesGpu(0, startRate);
    d.codec = openDecoder(codec, params, gpu, &err);
    if (!d.codec && gpu) {
        gpuOpens = false;
        d.codec = openDecoder(codec, params, false, &err);
    }
    if (!d.codec) {
        emit run->failed(QStringLiteral("decoder: %1").arg(errorText(err)));
        return;
    }
    emit run->opened(durationMs, d.codec->hw_device_ctx != nullptr);

    d.packet = av_packet_alloc();
    d.frame = av_frame_alloc();
    d.downloaded = av_frame_alloc();
    d.skipped = av_frame_alloc();
    FrameConverter converter;

    qint64 target = clampMs(startMs);
    bool seekPending = true;
    // Frames before this media time are decoded but not shown.
    qint64 showFrom = 0;
    bool shown = false; // a frame shown since the last seek
    bool fileRead = false; // every packet sent, the decoder draining
    bool atEnd = false;
    bool playing = false;
    double rate = 1;
    int seenChanges = -1;
    Clock::time_point anchorWall = Clock::now();
    qint64 anchorMs = 0;
    qint64 lastShownMs = target;
    int errors = 0;
    bool switchDecoder = false;

    // Opens the decoder again and goes back to the last frame shown. With
    // next, the picture goes on with the frame after it.
    const auto reopen = [&](bool hardware, bool next) -> bool {
        avcodec_free_context(&d.codec);
        d.codec = openDecoder(codec, params, hardware, &err);
        if (!d.codec && hardware) {
            gpuOpens = false;
            d.codec = openDecoder(codec, params, false, &err);
        }
        if (!d.codec) {
            emit run->failed(QStringLiteral("decoder: %1").arg(errorText(err)));
            return false;
        }
        // A seek asked at the same time wins over the last position.
        const bool resume = shown && !seekPending;
        target = resume ? lastShownMs : target;
        seekPending = true;
        if (resume && next)
            showFrom = lastShownMs + frameMs / 2;
        return true;
    };

    const auto recover = [&]() -> bool {
        ++errors;
        if (errors > RecordingDecoder::kErrorsBeforeSoftware)
            return true; // as LiveDecoder: a damaged packet only loses its frame
        const bool hardware =
            d.codec->hw_device_ctx != nullptr && RecordingDecoder::usesGpu(errors, rate);
        if (!reopen(hardware, true))
            return false;
        emit run->recovered(d.codec->hw_device_ctx != nullptr);
        return true;
    };

    while (true) {
        {
            std::unique_lock lock(run->mutex);
            run->wake.wait(lock, [&] {
                return run->stop || run->seekTo || run->changes != seenChanges
                    || (!atEnd && (run->playing || !shown || seekPending));
            });
            if (run->stop)
                return;
            if (run->seekTo) {
                target = clampMs(*run->seekTo);
                run->seekTo.reset();
                seekPending = true;
                showFrom = target - frameMs / 2;
            }
            if (run->changes != seenChanges) {
                seenChanges = run->changes;
                playing = run->playing;
                rate = run->rate > 0 ? run->rate : 1;
                anchorWall = Clock::now();
                anchorMs = lastShownMs;
                switchDecoder = gpuAvailable && gpuOpens
                    && RecordingDecoder::usesGpu(errors, rate) != (d.codec->hw_device_ctx != nullptr);
            }
        }
        if (switchDecoder) {
            switchDecoder = false;
            if (!reopen(d.codec->hw_device_ctx == nullptr, playing))
                return;
            emit run->switched(d.codec->hw_device_ctx != nullptr);
        }
        if (seekPending) {
            seekPending = false;
            shown = false;
            fileRead = false;
            atEnd = false;
            if (showFrom > target)
                showFrom = qMax(showFrom, target - frameMs / 2);
            else
                showFrom = target - frameMs / 2;
            av_seek_frame(d.format, video, av_rescale_q(target, ms, tb) + firstPts,
                          AVSEEK_FLAG_BACKWARD);
            avcodec_flush_buffers(d.codec);
            av_frame_unref(d.skipped);
        }

        err = avcodec_receive_frame(d.codec, d.frame);
        if (err == AVERROR(EAGAIN)) {
            if (fileRead)
                continue;
            err = av_read_frame(d.format, d.packet);
            if (err == AVERROR_EOF) {
                fileRead = true;
                avcodec_send_packet(d.codec, nullptr);
                continue;
            }
            if (err < 0) {
                if (!interrupted(run))
                    emit run->failed(QStringLiteral("read: %1").arg(errorText(err)));
                return;
            }
            if (d.packet->stream_index == video) {
                err = avcodec_send_packet(d.codec, d.packet);
                if (err < 0 && err != AVERROR(EAGAIN) && !recover())
                    return;
            }
            av_packet_unref(d.packet);
            continue;
        }
        if (err == AVERROR_EOF) {
            // A seek between the last frame and the end shows the last frame.
            if (!shown && d.skipped->buf[0]) {
                QVideoFrame frame = converter.convert(d.skipped);
                const int64_t pts = d.skipped->best_effort_timestamp;
                lastShownMs = pts != AV_NOPTS_VALUE ? av_rescale_q(pts - firstPts, tb, ms) : 0;
                av_frame_unref(d.skipped);
                if (frame.isValid()) {
                    run->offer(std::move(frame), lastShownMs);
                    shown = true;
                }
            }
            atEnd = true;
            emit run->ended();
            continue;
        }
        if (err < 0) {
            if (!recover())
                return;
            continue;
        }

        AVFrame* decoded = d.frame;
        bool failedFrame = false;
        int pending = g_failFrames.load();
        while (pending > 0 && !g_failFrames.compare_exchange_weak(pending, pending - 1)) {}
        if (pending > 0)
            failedFrame = true;
        else if (decoded->format == AV_PIX_FMT_VAAPI) {
            if (download(decoded, d.downloaded))
                decoded = d.downloaded;
            else
                failedFrame = true;
        }
        if (failedFrame) {
            av_frame_unref(d.frame);
            if (!recover())
                return;
            continue;
        }

        const int64_t pts = decoded->best_effort_timestamp != AV_NOPTS_VALUE
            ? decoded->best_effort_timestamp
            : decoded->pts;
        const qint64 frameAt = pts != AV_NOPTS_VALUE ? av_rescale_q(pts - firstPts, tb, ms) : 0;
        if (frameAt < showFrom) {
            av_frame_unref(d.skipped);
            av_frame_move_ref(d.skipped, decoded);
            av_frame_unref(d.frame);
            continue;
        }

        if (playing && shown) {
            const auto due = anchorWall
                + std::chrono::milliseconds(qint64((frameAt - anchorMs) / rate));
            const auto now = Clock::now();
            if (due > now) {
                std::unique_lock lock(run->mutex);
                const bool interruptedWait = run->wake.wait_until(lock, due, [&] {
                    return run->stop || run->seekTo || run->changes != seenChanges;
                });
                if (interruptedWait) {
                    // A seek, a pause or a new rate: this frame is skipped.
                    av_frame_unref(d.frame);
                    continue;
                }
            } else if (now - due > std::chrono::seconds(1)) {
                // Far behind (a high rate on a slow machine): start again here.
                anchorWall = now;
                anchorMs = frameAt;
            } else if (now - due > std::chrono::milliseconds(100)) {
                av_frame_unref(d.frame);
                continue;
            }
        }

        QVideoFrame frame = converter.convert(decoded);
        av_frame_unref(d.frame);
        if (!frame.isValid())
            continue;
        run->offer(std::move(frame), frameAt);
        lastShownMs = frameAt;
        if (!shown) {
            shown = true;
            anchorWall = Clock::now();
            anchorMs = frameAt;
        }
    }
}

} // namespace

RecordingDecoder::RecordingDecoder(QObject* parent) : QObject(parent) {
    static const bool registered = [] {
        qAddPostRoutine([] {
            auto& w = workers();
            std::unique_lock lock(w.mutex);
            for (const auto& run : w.runs) {
                std::lock_guard runLock(run->mutex);
                run->stop = true;
                run->wake.notify_all();
            }
            w.idle.wait_for(lock, std::chrono::seconds(2), [&] { return w.runs.empty(); });
        });
        return true;
    }();
    Q_UNUSED(registered);
}

RecordingDecoder::~RecordingDecoder() {
    stop();
}

void RecordingDecoder::open(Source source, qint64 startMs, bool playing, double rate) {
    stop();
    auto run = std::make_shared<RecordingDecoderRun>();
    run->playing = playing;
    run->rate = rate;
    m_run = run;
    m_positionMs = startMs;
    RecordingDecoderRun* current = run.get();
    connect(current, &RecordingDecoderRun::opened, this, [this, current](qint64 ms, bool hw) {
        if (m_run.get() == current)
            emit opened(ms, hw);
    });
    connect(current, &RecordingDecoderRun::frameReady, this, [this, current] {
        if (m_run.get() == current)
            emit frameReady();
    });
    connect(current, &RecordingDecoderRun::switched, this, [this, current](bool hw) {
        if (m_run.get() == current)
            emit switched(hw);
    });
    connect(current, &RecordingDecoderRun::recovered, this, [this, current](bool hw) {
        if (m_run.get() == current)
            emit recovered(hw);
    });
    connect(current, &RecordingDecoderRun::ended, this, [this, current] {
        if (m_run.get() == current)
            emit ended();
    });
    connect(current, &RecordingDecoderRun::failed, this, [this, current](const QString& message) {
        if (m_run.get() != current)
            return;
        m_run.reset();
        emit failed(message);
    });

    {
        std::lock_guard lock(workers().mutex);
        workers().runs.insert(run);
    }
    std::thread([run, source = std::move(source), startMs] {
        play(run.get(), source, startMs);
        std::lock_guard lock(workers().mutex);
        workers().runs.erase(run);
        workers().idle.notify_all();
    }).detach();
}

void RecordingDecoder::seek(qint64 ms) {
    if (!m_run)
        return;
    std::lock_guard lock(m_run->mutex);
    m_run->seekTo = ms;
    m_run->wake.notify_all();
}

void RecordingDecoder::setPlaying(bool playing) {
    if (!m_run)
        return;
    std::lock_guard lock(m_run->mutex);
    m_run->playing = playing;
    ++m_run->changes;
    m_run->wake.notify_all();
}

void RecordingDecoder::setRate(double rate) {
    if (!m_run)
        return;
    std::lock_guard lock(m_run->mutex);
    m_run->rate = rate;
    ++m_run->changes;
    m_run->wake.notify_all();
}

void RecordingDecoder::stop() {
    if (!m_run)
        return;
    {
        std::lock_guard lock(m_run->mutex);
        m_run->stop = true;
        m_run->wake.notify_all();
    }
    QObject::disconnect(m_run.get(), nullptr, this, nullptr);
    m_run.reset();
}

QVideoFrame RecordingDecoder::takeFrame() {
    if (!m_run)
        return {};
    qint64 ms = 0;
    QVideoFrame frame = m_run->take(&ms);
    if (frame.isValid())
        m_positionMs = ms;
    return frame;
}

void RecordingDecoder::failNextFramesForTest(int n) {
    g_failFrames = n;
}

#include "RecordingDecoder.moc"
