// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QString>
#include <QVideoFrame>
#include <QVideoFrameFormat>

struct AVBufferRef;
struct AVCodec;
struct AVCodecContext;
struct AVCodecParameters;
struct AVFrame;
struct SwsContext;

// What the FFmpeg decoders share: turning decoded frames into QVideoFrames
// and opening a decoder on the GPU (VA-API) when the system allows it.
namespace FfmpegVideo {

QString errorText(int err);

// The Qt pixel format of an FFmpeg one (AVPixelFormat), or
// Format_Invalid when frames of that format are converted first.
QVideoFrameFormat::PixelFormat pixelFormatFor(int avPixelFormat);

// Turns decoded frames into QVideoFrames, converting formats Qt can't show.
class FrameConverter {
  public:
    FrameConverter() = default;
    FrameConverter(const FrameConverter&) = delete;
    FrameConverter& operator=(const FrameConverter&) = delete;
    ~FrameConverter();

    QVideoFrame convert(AVFrame* frame);

  private:
    AVFrame* toYuv420(AVFrame* frame);

    SwsContext* m_sws = nullptr;
    AVFrame* m_converted = nullptr;
};

// One VA-API device for every decoder, made on first use; null when there
// is no usable GPU driver or REEFRAME_HW_DECODE=0.
AVBufferRef* vaapiDevice();
bool decodesOnVaapi(const AVCodec* codec);
// An opened decoder for params, on the GPU when hardware is true; null on
// failure, with the FFmpeg error in err.
AVCodecContext* openDecoder(const AVCodec* codec, const AVCodecParameters* params, bool hardware,
                            int* err);
// Copies a VA-API surface to memory (NV12) into out. False when the GPU
// reports an error for the surface.
bool download(AVFrame* surface, AVFrame* out);

} // namespace FfmpegVideo
