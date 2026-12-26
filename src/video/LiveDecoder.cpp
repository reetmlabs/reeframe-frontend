// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveDecoder.h"
#include <QAbstractVideoBuffer>
#include <QCoreApplication>
#include <QMutex>
#include <QMutexLocker>
#include <QtGlobal>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <set>
#include <thread>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

// One stream being decoded. Shared by the decoder and its worker thread, so
// the worker can finish after the decoder is gone; signals reach the decoder
// only while it still listens.
class LiveDecoderRun : public QObject {
    Q_OBJECT
  public:
    std::atomic<bool> stop{false};

    void offer(QVideoFrame frame) {
        bool notify = false;
        {
            QMutexLocker lock(&m_mutex);
            m_latest = std::move(frame);
            notify = !m_pending;
            m_pending = true;
        }
        if (notify)
            emit frameReady();
    }
    QVideoFrame take() {
        QMutexLocker lock(&m_mutex);
        m_pending = false;
        return std::exchange(m_latest, QVideoFrame{});
    }

  signals:
    void opened(bool hardware);
    void keyframe();
    void frameReady();
    void failed(const QString& message);

  private:
    QMutex m_mutex;
    QVideoFrame m_latest;
    bool m_pending = false;
};

namespace {

// Runs still working, so stopAll() can end them before the process exits.
struct Workers {
    std::mutex mutex;
    std::condition_variable idle;
    std::set<std::shared_ptr<LiveDecoderRun>> runs;
};
Workers& workers() {
    static Workers w;
    return w;
}

QString errorText(int err) {
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(err, buf, sizeof buf);
    return QString::fromUtf8(buf);
}

// A decoded AVFrame shown without copying: the frame holds a reference to
// FFmpeg's buffer until Qt is done with it.
class AVFrameVideoBuffer : public QAbstractVideoBuffer {
  public:
    AVFrameVideoBuffer(AVFrame* frame, const QVideoFrameFormat& format)
        : m_frame(av_frame_clone(frame)), m_format(format) {}
    ~AVFrameVideoBuffer() override { av_frame_free(&m_frame); }

    MapData map(QVideoFrame::MapMode) override {
        MapData data;
        if (!m_frame)
            return data;
        const auto* desc = av_pix_fmt_desc_get(AVPixelFormat(m_frame->format));
        data.planeCount = av_pix_fmt_count_planes(AVPixelFormat(m_frame->format));
        for (int i = 0; i < data.planeCount && i < 4; ++i) {
            const int rows = (i == 0 || i == 3)
                ? m_frame->height
                : AV_CEIL_RSHIFT(m_frame->height, desc->log2_chroma_h);
            data.data[i] = m_frame->data[i];
            data.bytesPerLine[i] = m_frame->linesize[i];
            data.dataSize[i] = m_frame->linesize[i] * rows;
        }
        return data;
    }
    QVideoFrameFormat format() const override { return m_format; }

  private:
    AVFrame* m_frame;
    QVideoFrameFormat m_format;
};

QVideoFrameFormat::ColorSpace colorSpaceOf(const AVFrame* frame) {
    switch (frame->colorspace) {
    case AVCOL_SPC_BT709: return QVideoFrameFormat::ColorSpace_BT709;
    case AVCOL_SPC_BT2020_NCL:
    case AVCOL_SPC_BT2020_CL: return QVideoFrameFormat::ColorSpace_BT2020;
    case AVCOL_SPC_UNSPECIFIED:
        return frame->height > 576 ? QVideoFrameFormat::ColorSpace_BT709
                                   : QVideoFrameFormat::ColorSpace_BT601;
    default: return QVideoFrameFormat::ColorSpace_BT601;
    }
}

// Turns decoded frames into QVideoFrames, converting formats Qt can't show.
class FrameConverter {
  public:
    ~FrameConverter() {
        sws_freeContext(m_sws);
        av_frame_free(&m_converted);
    }

    QVideoFrame convert(AVFrame* frame) {
        auto pixelFormat = LiveDecoder::pixelFormatFor(frame->format);
        if (pixelFormat == QVideoFrameFormat::Format_Invalid) {
            frame = toYuv420(frame);
            if (!frame)
                return {};
            pixelFormat = QVideoFrameFormat::Format_YUV420P;
        }
        QVideoFrameFormat format(QSize(frame->width, frame->height), pixelFormat);
        format.setColorSpace(colorSpaceOf(frame));
        const bool full = frame->color_range == AVCOL_RANGE_JPEG
            || frame->format == AV_PIX_FMT_YUVJ420P || frame->format == AV_PIX_FMT_YUVJ422P;
        format.setColorRange(full ? QVideoFrameFormat::ColorRange_Full
                                  : QVideoFrameFormat::ColorRange_Video);
        return QVideoFrame(std::make_unique<AVFrameVideoBuffer>(frame, format));
    }

  private:
    AVFrame* toYuv420(AVFrame* frame) {
        m_sws = sws_getCachedContext(m_sws, frame->width, frame->height,
                                     AVPixelFormat(frame->format), frame->width, frame->height,
                                     AV_PIX_FMT_YUV420P, SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (!m_sws)
            return nullptr;
        if (!m_converted)
            m_converted = av_frame_alloc();
        av_frame_unref(m_converted);
        m_converted->format = AV_PIX_FMT_YUV420P;
        m_converted->width = frame->width;
        m_converted->height = frame->height;
        if (av_frame_get_buffer(m_converted, 0) < 0)
            return nullptr;
        sws_scale(m_sws, frame->data, frame->linesize, 0, frame->height, m_converted->data,
                  m_converted->linesize);
        av_frame_copy_props(m_converted, frame);
        return m_converted;
    }

    SwsContext* m_sws = nullptr;
    AVFrame* m_converted = nullptr;
};

// One VA-API device for every decoder, made on first use; null when there
// is no usable GPU driver or REEFRAME_HW_DECODE=0.
AVBufferRef* vaapiDevice() {
    static AVBufferRef* device = [] {
        AVBufferRef* d = nullptr;
        if (qEnvironmentVariable("REEFRAME_HW_DECODE") == QLatin1String("0"))
            return d;
        if (av_hwdevice_ctx_create(&d, AV_HWDEVICE_TYPE_VAAPI, nullptr, nullptr, 0) < 0)
            d = nullptr;
        return d;
    }();
    return device;
}

bool decodesOnVaapi(const AVCodec* codec) {
    for (int i = 0;; ++i) {
        const AVCodecHWConfig* config = avcodec_get_hw_config(codec, i);
        if (!config)
            return false;
        if ((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)
            && config->device_type == AV_HWDEVICE_TYPE_VAAPI)
            return true;
    }
}

// Takes VA-API surfaces when the decoder offers them for this stream, else
// its software format.
AVPixelFormat pickFormat(AVCodecContext*, const AVPixelFormat* formats) {
    const AVPixelFormat* f = formats;
    for (; *f != AV_PIX_FMT_NONE; ++f) {
        if (*f == AV_PIX_FMT_VAAPI)
            return *f;
    }
    for (f = formats; *f != AV_PIX_FMT_NONE; ++f) {
        if (!(av_pix_fmt_desc_get(*f)->flags & AV_PIX_FMT_FLAG_HWACCEL))
            return *f;
    }
    return AV_PIX_FMT_NONE;
}

// An opened decoder for params, on the GPU when possible.
AVCodecContext* openDecoder(const AVCodec* codec, const AVCodecParameters* params, bool hardware,
                            int* err) {
    AVCodecContext* ctx = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(ctx, params);
    ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;
    // Frame threads would each hold back a frame; slice threads don't.
    ctx->thread_type = FF_THREAD_SLICE;
    ctx->thread_count = 2;
    if (hardware) {
        ctx->hw_device_ctx = av_buffer_ref(vaapiDevice());
        ctx->get_format = &pickFormat;
    }
    if ((*err = avcodec_open2(ctx, codec, nullptr)) < 0)
        avcodec_free_context(&ctx);
    return ctx;
}

int interrupted(void* opaque) {
    return static_cast<LiveDecoderRun*>(opaque)->stop.load(std::memory_order_relaxed) ? 1 : 0;
}

struct Decoding {
    AVFormatContext* format = nullptr;
    AVCodecContext* codec = nullptr;
    AVPacket* packet = nullptr;
    AVFrame* frame = nullptr;
    AVFrame* downloaded = nullptr;
    ~Decoding() {
        av_frame_free(&downloaded);
        av_frame_free(&frame);
        av_packet_free(&packet);
        avcodec_free_context(&codec);
        avformat_close_input(&format);
    }
};

// The worker: opens url, then decodes until stopped or the stream fails.
void decode(LiveDecoderRun* run, const QUrl& url) {
    Decoding d;
    d.format = avformat_alloc_context();
    d.format->interrupt_callback = {&interrupted, run};
    d.format->flags |= AVFMT_FLAG_NOBUFFER;

    AVDictionary* options = nullptr;
    for (const auto& [key, value] : LiveDecoder::openOptions(url))
        av_dict_set(&options, key.constData(), value.constData(), 0);
    int err = avformat_open_input(&d.format, url.toEncoded().constData(), nullptr, &options);
    av_dict_free(&options);
    if (err < 0) {
        if (!run->stop)
            emit run->failed(QStringLiteral("open: %1").arg(errorText(err)));
        return;
    }

    int video = av_find_best_stream(d.format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    // A restream's SDP names the codec, so the stream is only analysed when
    // it doesn't, which saves the seconds the analysis takes.
    if (video < 0 || d.format->streams[video]->codecpar->codec_id == AV_CODEC_ID_NONE) {
        if ((err = avformat_find_stream_info(d.format, nullptr)) < 0) {
            if (!run->stop)
                emit run->failed(QStringLiteral("analyse: %1").arg(errorText(err)));
            return;
        }
        video = av_find_best_stream(d.format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    }
    if (video < 0) {
        emit run->failed(QStringLiteral("no video in the stream"));
        return;
    }
    for (unsigned i = 0; i < d.format->nb_streams; ++i) {
        if (int(i) != video)
            d.format->streams[i]->discard = AVDISCARD_ALL;
    }

    const AVCodecParameters* params = d.format->streams[video]->codecpar;
    const AVCodec* codec = avcodec_find_decoder(params->codec_id);
    if (!codec) {
        emit run->failed(QStringLiteral("no decoder for %1").arg(avcodec_get_name(params->codec_id)));
        return;
    }
    const bool hardware = vaapiDevice() && decodesOnVaapi(codec);
    d.codec = openDecoder(codec, params, hardware, &err);
    if (!d.codec && hardware)
        d.codec = openDecoder(codec, params, false, &err);
    if (!d.codec) {
        emit run->failed(QStringLiteral("decoder: %1").arg(errorText(err)));
        return;
    }
    emit run->opened(d.codec->hw_device_ctx != nullptr);

    d.packet = av_packet_alloc();
    d.frame = av_frame_alloc();
    d.downloaded = av_frame_alloc();
    FrameConverter converter;
    bool sawKeyframe = false;
    while (!run->stop) {
        if ((err = av_read_frame(d.format, d.packet)) < 0) {
            if (!run->stop)
                emit run->failed(err == AVERROR_EOF ? QStringLiteral("end of stream")
                                                    : QStringLiteral("read: %1").arg(errorText(err)));
            return;
        }
        if (d.packet->stream_index != video) {
            av_packet_unref(d.packet);
            continue;
        }
        if (!sawKeyframe && (d.packet->flags & AV_PKT_FLAG_KEY)) {
            sawKeyframe = true;
            emit run->keyframe();
        }
        err = avcodec_send_packet(d.codec, d.packet);
        av_packet_unref(d.packet);
        // A damaged packet only loses its own frame; the decoder recovers.
        if (err < 0 && err != AVERROR(EAGAIN))
            continue;
        while (avcodec_receive_frame(d.codec, d.frame) == 0) {
            AVFrame* decoded = d.frame;
            // GPU surfaces are copied to memory as NV12 to be shown.
            if (decoded->format == AV_PIX_FMT_VAAPI) {
                av_frame_unref(d.downloaded);
                if (av_hwframe_transfer_data(d.downloaded, decoded, 0) < 0) {
                    av_frame_unref(d.frame);
                    continue;
                }
                av_frame_copy_props(d.downloaded, decoded);
                decoded = d.downloaded;
            }
            QVideoFrame shown = converter.convert(decoded);
            av_frame_unref(d.frame);
            if (shown.isValid())
                run->offer(std::move(shown));
        }
    }
}

} // namespace

LiveDecoder::LiveDecoder(QObject* parent) : QObject(parent) {
    static const bool registered = [] {
        qAddPostRoutine([] { LiveDecoder::stopAll(2000); });
        return true;
    }();
    Q_UNUSED(registered);
}

LiveDecoder::~LiveDecoder() {
    stop();
}

void LiveDecoder::start(const QUrl& url) {
    stop();
    auto run = std::make_shared<LiveDecoderRun>();
    m_run = run;
    // Only the current run's signals count; a stopped one may still emit.
    LiveDecoderRun* current = run.get();
    const auto ifCurrent = [this, current](auto signal) {
        return [this, current, signal] {
            if (m_run.get() == current)
                emit (this->*signal)();
        };
    };
    connect(current, &LiveDecoderRun::opened, this, [this, current](bool hardware) {
        if (m_run.get() == current)
            emit opened(hardware);
    });
    connect(current, &LiveDecoderRun::keyframe, this, ifCurrent(&LiveDecoder::keyframe));
    connect(current, &LiveDecoderRun::frameReady, this, ifCurrent(&LiveDecoder::frameReady));
    connect(current, &LiveDecoderRun::failed, this, [this, current](const QString& message) {
        if (m_run.get() != current)
            return;
        m_run.reset();
        emit failed(message);
    });

    {
        std::lock_guard lock(workers().mutex);
        workers().runs.insert(run);
    }
    std::thread([run, url] {
        decode(run.get(), url);
        std::lock_guard lock(workers().mutex);
        workers().runs.erase(run);
        workers().idle.notify_all();
    }).detach();
}

void LiveDecoder::stop() {
    if (!m_run)
        return;
    m_run->stop = true;
    QObject::disconnect(m_run.get(), nullptr, this, nullptr);
    m_run.reset();
}

QVideoFrame LiveDecoder::takeFrame() {
    return m_run ? m_run->take() : QVideoFrame{};
}

QList<std::pair<QByteArray, QByteArray>> LiveDecoder::openOptions(const QUrl& url) {
    QList<std::pair<QByteArray, QByteArray>> options{
        {"fflags", "nobuffer"},
        // Only used when the stream doesn't name its codec.
        {"analyzeduration", "100000"},
    };
    if (url.scheme() == QLatin1String("rtsp")) {
        options.append(std::pair<QByteArray, QByteArray>("rtsp_transport", "tcp"));
        // Audio isn't played, so it isn't set up either.
        options.append(std::pair<QByteArray, QByteArray>("allowed_media_types", "video"));
        // Socket timeout in microseconds; the restream may hold its answer
        // until the camera's stream is ready.
        options.append(std::pair<QByteArray, QByteArray>("timeout", "10000000"));
    }
    return options;
}

QVideoFrameFormat::PixelFormat LiveDecoder::pixelFormatFor(int avPixelFormat) {
    switch (avPixelFormat) {
    case AV_PIX_FMT_YUV420P:
    case AV_PIX_FMT_YUVJ420P: return QVideoFrameFormat::Format_YUV420P;
    case AV_PIX_FMT_YUV422P:
    case AV_PIX_FMT_YUVJ422P: return QVideoFrameFormat::Format_YUV422P;
    case AV_PIX_FMT_NV12: return QVideoFrameFormat::Format_NV12;
    case AV_PIX_FMT_P010: return QVideoFrameFormat::Format_P010;
    case AV_PIX_FMT_YUV420P10LE: return QVideoFrameFormat::Format_YUV420P10;
    default: return QVideoFrameFormat::Format_Invalid;
    }
}

void LiveDecoder::stopAll(int waitMs) {
    auto& w = workers();
    std::unique_lock lock(w.mutex);
    for (const auto& run : w.runs)
        run->stop = true;
    w.idle.wait_for(lock, std::chrono::milliseconds(waitMs), [&] { return w.runs.empty(); });
}

#include "LiveDecoder.moc"
