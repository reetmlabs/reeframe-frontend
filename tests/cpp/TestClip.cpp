// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "TestClip.h"
#include <cstring>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

bool writeClip(const QString& path, int w, int h, int frames) {
    AVFormatContext* out = nullptr;
    const QByteArray file = path.toUtf8();
    const char* container = path.endsWith(QLatin1String(".mp4")) ? "mp4" : "mpegts";
    if (avformat_alloc_output_context2(&out, nullptr, container, file.constData()) < 0)
        return false;
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_MPEG4);
    AVCodecContext* enc = codec ? avcodec_alloc_context3(codec) : nullptr;
    bool ok = enc != nullptr;
    AVStream* stream = ok ? avformat_new_stream(out, nullptr) : nullptr;
    if (ok) {
        enc->width = w;
        enc->height = h;
        enc->pix_fmt = AV_PIX_FMT_YUV420P;
        enc->time_base = {1, 10};
        enc->gop_size = 5;
        if (out->oformat->flags & AVFMT_GLOBALHEADER)
            enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        if (stream)
            stream->time_base = enc->time_base; // a hint; the muxer may pick its own
        ok = stream && avcodec_open2(enc, codec, nullptr) >= 0
            && avcodec_parameters_from_context(stream->codecpar, enc) >= 0
            && avio_open(&out->pb, file.constData(), AVIO_FLAG_WRITE) >= 0
            && avformat_write_header(out, nullptr) >= 0;
    }
    AVFrame* frame = av_frame_alloc();
    AVPacket* packet = av_packet_alloc();
    if (ok) {
        frame->format = enc->pix_fmt;
        frame->width = w;
        frame->height = h;
        ok = av_frame_get_buffer(frame, 0) >= 0;
    }
    for (int i = 0; ok && i <= frames; ++i) {
        const bool flush = i == frames;
        if (!flush) {
            av_frame_make_writable(frame);
            // A grey picture with a light bar that moves one step a frame,
            // so frames between keyframes are coded as changes.
            for (int p = 0; p < 3; ++p)
                memset(frame->data[p], 128, frame->linesize[p] * (p ? h / 2 : h));
            const int bar = (i * 4) % (w - 8);
            for (int y = 0; y < h; ++y)
                memset(frame->data[0] + y * frame->linesize[0] + bar, 235, 8);
            frame->pts = i;
        }
        avcodec_send_frame(enc, flush ? nullptr : frame);
        while (avcodec_receive_packet(enc, packet) == 0) {
            av_packet_rescale_ts(packet, enc->time_base, stream->time_base);
            packet->stream_index = stream->index;
            av_interleaved_write_frame(out, packet);
        }
    }
    if (ok)
        ok = av_write_trailer(out) >= 0;
    av_packet_free(&packet);
    av_frame_free(&frame);
    avcodec_free_context(&enc);
    if (out && out->pb)
        avio_closep(&out->pb);
    avformat_free_context(out);
    return ok;
}
