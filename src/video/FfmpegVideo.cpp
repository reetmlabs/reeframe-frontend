// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "FfmpegVideo.h"
#include <QAbstractVideoBuffer>
#include <QtGlobal>
#include <memory>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

namespace {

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

} // namespace

namespace FfmpegVideo {

QString errorText(int err) {
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(err, buf, sizeof buf);
    return QString::fromUtf8(buf);
}

QVideoFrameFormat::PixelFormat pixelFormatFor(int avPixelFormat) {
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

FrameConverter::~FrameConverter() {
    sws_freeContext(m_sws);
    av_frame_free(&m_converted);
}

QVideoFrame FrameConverter::convert(AVFrame* frame) {
        auto pixelFormat = pixelFormatFor(frame->format);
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

AVFrame* FrameConverter::toYuv420(AVFrame* frame) {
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

} // namespace FfmpegVideo

namespace {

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

} // namespace

namespace FfmpegVideo {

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

bool download(AVFrame* surface, AVFrame* out) {
    av_frame_unref(out);
    if (av_hwframe_transfer_data(out, surface, 0) < 0)
        return false;
    av_frame_copy_props(out, surface);
    return true;
}

} // namespace FfmpegVideo
