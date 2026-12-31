// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveDecoder.h"
#include "LivePackets.h"
#include "PinnedTlsTunnel.h"
#include "FfmpegVideo.h"
#include <QAbstractVideoBuffer>
#include <QCoreApplication>
#include <QMutex>
#include <QMutexLocker>
#include <QtGlobal>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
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

using namespace FfmpegVideo;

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

// Sends d.packet to the decoder and shows what comes out.
void decodePacket(LiveDecoderRun* run, Decoding& d, FrameConverter& converter) {
    const int err = avcodec_send_packet(d.codec, d.packet);
    av_packet_unref(d.packet);
    // A damaged packet only loses its own frame; the decoder recovers.
    if (err < 0 && err != AVERROR(EAGAIN))
        return;
    while (avcodec_receive_frame(d.codec, d.frame) == 0) {
        AVFrame* decoded = d.frame;
        // GPU surfaces are copied to memory as NV12 to be shown.
        if (decoded->format == AV_PIX_FMT_VAAPI) {
            if (!download(decoded, d.downloaded)) {
                av_frame_unref(d.frame);
                continue;
            }
            decoded = d.downloaded;
        }
        QVideoFrame shown = converter.convert(decoded);
        av_frame_unref(d.frame);
        if (shown.isValid())
            run->offer(std::move(shown));
    }
}

// The worker: opens url, then decodes until stopped or the stream fails.
struct Opening {
    QUrl url;
    QString username;
    QString password;
    QString fingerprint;
};

void decode(LiveDecoderRun* run, const Opening& opening) {
    const QUrl& url = opening.url;
    // rtsps goes through a tunnel that holds the server to the pinned
    // certificate; FFmpeg talks plain RTSP to it.
    std::unique_ptr<PinnedTlsTunnel> tunnel;
    QUrl target = url;
    if (url.scheme() == QLatin1String("rtsps")) {
        if (opening.fingerprint.isEmpty()) {
            emit run->failed(QStringLiteral("open: the restream's certificate isn't known, so it isn't played"));
            return;
        }
        tunnel = std::make_unique<PinnedTlsTunnel>(url.host(), url.port(322), opening.fingerprint);
        if (!tunnel->localPort()) {
            emit run->failed(QStringLiteral("open: no local port for the restream"));
            return;
        }
        target.setScheme(QStringLiteral("rtsp"));
        target.setHost(QStringLiteral("127.0.0.1"));
        target.setPort(tunnel->localPort());
    }
    QByteArray address = LiveDecoder::openAddress(target, opening.username, opening.password);

    Decoding d;
    d.format = avformat_alloc_context();
    d.format->interrupt_callback = {&interrupted, run};
    d.format->flags |= AVFMT_FLAG_NOBUFFER;

    AVDictionary* options = nullptr;
    for (const auto& [key, value] : LiveDecoder::openOptions(url))
        av_dict_set(&options, key.constData(), value.constData(), 0);
    int err = avformat_open_input(&d.format, address.constData(), nullptr, &options);
    av_dict_free(&options);
    // The login has done its job; this copy of it goes.
    address.fill('\0');
    if (err < 0) {
        if (run->stop)
            return;
        if (tunnel && tunnel->refused())
            emit run->failed(QStringLiteral("open: the restream showed another certificate than the trusted one"));
        else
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
        decodePacket(run, d, converter);
    }
}

// Decodes from access units a WebRTC session delivers, until stopped or the
// session ends. The decoder opens on the first one, a keyframe.
void decodePackets(LiveDecoderRun* run, const std::shared_ptr<LivePackets>& packets) {
    Decoding d;
    d.packet = av_packet_alloc();
    d.frame = av_frame_alloc();
    d.downloaded = av_frame_alloc();
    FrameConverter converter;
    LivePackets::Packet in;
    LivePackets::Codec openedFor = LivePackets::Codec::None;
    while (!run->stop) {
        if (!packets->pop(&in, 100)) {
            QString reason;
            if (packets->isClosed(&reason)) {
                if (!run->stop)
                    emit run->failed(reason.isEmpty() ? QStringLiteral("end of stream") : reason);
                return;
            }
            continue;
        }
        // Another quality of the camera may come in another codec, from its
        // keyframe on: the decoder opens again for it.
        if (d.codec && in.codec != openedFor && in.codec != LivePackets::Codec::None)
            avcodec_free_context(&d.codec);
        if (!d.codec) {
            openedFor = in.codec;
            const AVCodec* codec = avcodec_find_decoder(in.codec == LivePackets::Codec::H265
                                                            ? AV_CODEC_ID_HEVC
                                                            : AV_CODEC_ID_H264);
            if (!codec) {
                emit run->failed(QStringLiteral("no decoder for the WebRTC video"));
                return;
            }
            AVCodecParameters* params = avcodec_parameters_alloc();
            params->codec_type = AVMEDIA_TYPE_VIDEO;
            params->codec_id = codec->id;
            int err = 0;
            const bool hardware = vaapiDevice() && decodesOnVaapi(codec);
            d.codec = openDecoder(codec, params, hardware, &err);
            if (!d.codec && hardware)
                d.codec = openDecoder(codec, params, false, &err);
            avcodec_parameters_free(&params);
            if (!d.codec) {
                emit run->failed(QStringLiteral("decoder: %1").arg(errorText(err)));
                return;
            }
            emit run->opened(d.codec->hw_device_ctx != nullptr);
            emit run->keyframe();
        }
        if (av_new_packet(d.packet, int(in.data.size())) < 0)
            continue;
        memcpy(d.packet->data, in.data.constData(), size_t(in.data.size()));
        if (in.keyframe)
            d.packet->flags |= AV_PKT_FLAG_KEY;
        decodePacket(run, d, converter);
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

void LiveDecoder::start(const QUrl& url, const QString& username, const QString& password,
                        const QString& fingerprint) {
    auto run = attachRun();
    runWorker(run, [opening = Opening{url, username, password, fingerprint}](LiveDecoderRun* r) {
        decode(r, opening);
    });
}

std::shared_ptr<LiveDecoderRun> LiveDecoder::attachRun() {
    stop();
    auto run = std::make_shared<LiveDecoderRun>();
    m_run = run;
    // Only the current run's signals count; a stopped one may still emit.
    LiveDecoderRun* current = run.get();
    const quint64 number = ++m_runNumber;
    const auto isCurrent = [this, number] { return m_run && m_runNumber == number; };
    const auto ifCurrent = [this, isCurrent](auto signal) {
        return [this, isCurrent, signal] {
            if (isCurrent())
                emit (this->*signal)();
        };
    };
    connect(current, &LiveDecoderRun::opened, this, [this, isCurrent](bool hardware) {
        if (isCurrent())
            emit opened(hardware);
    });
    connect(current, &LiveDecoderRun::keyframe, this, ifCurrent(&LiveDecoder::keyframe));
    connect(current, &LiveDecoderRun::frameReady, this, ifCurrent(&LiveDecoder::frameReady));
    connect(current, &LiveDecoderRun::failed, this, [this, isCurrent](const QString& message) {
        if (!isCurrent())
            return;
        m_run.reset();
        emit failed(message);
    });
    return run;
}

void LiveDecoder::start(std::shared_ptr<LivePackets> packets) {
    auto run = attachRun();
    runWorker(run, [packets = std::move(packets)](LiveDecoderRun* r) { decodePackets(r, packets); });
}

void LiveDecoder::runWorker(std::shared_ptr<LiveDecoderRun> run,
                            std::function<void(LiveDecoderRun*)> work) {
    {
        std::lock_guard lock(workers().mutex);
        workers().runs.insert(run);
    }
    std::thread([run, work = std::move(work)] {
        work(run.get());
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

QByteArray LiveDecoder::openAddress(const QUrl& url, const QString& username,
                                    const QString& password) {
    if (username.isEmpty() || !url.userInfo().isEmpty())
        return url.toEncoded();
    QUrl withLogin(url);
    withLogin.setUserName(username);
    withLogin.setPassword(password);
    return withLogin.toEncoded();
}

QList<std::pair<QByteArray, QByteArray>> LiveDecoder::openOptions(const QUrl& url) {
    QList<std::pair<QByteArray, QByteArray>> options{
        {"fflags", "nobuffer"},
        // Only used when the stream doesn't name its codec.
        {"analyzeduration", "100000"},
    };
    if (url.scheme() == QLatin1String("rtsp") || url.scheme() == QLatin1String("rtsps")) {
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
    return FfmpegVideo::pixelFormatFor(avPixelFormat);
}

void LiveDecoder::stopAll(int waitMs) {
    auto& w = workers();
    std::unique_lock lock(w.mutex);
    for (const auto& run : w.runs)
        run->stop = true;
    w.idle.wait_for(lock, std::chrono::milliseconds(waitMs), [&] { return w.runs.empty(); });
}

#include "LiveDecoder.moc"
