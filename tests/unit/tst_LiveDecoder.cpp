// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveDecoder.h"
#include "TestClip.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

extern "C" {
#include <libavutil/pixfmt.h>
}

namespace {

bool hasOption(const QUrl& url, const QByteArray& key, const QByteArray& value) {
    return LiveDecoder::openOptions(url).contains(std::pair{key, value});
}

} // namespace

class TestLiveDecoder : public QObject {
    Q_OBJECT

  private slots:
    void initTestCase() {
        // The same frames on every machine, with or without a GPU.
        qputenv("REEFRAME_HW_DECODE", "0");
    }

    void restreamsOpenOverTcpWithoutBufferingOrAudio() {
        const QUrl rtsp(QStringLiteral("rtsp://10.0.0.5:8590/cam/sub"));
        QVERIFY(hasOption(rtsp, "rtsp_transport", "tcp"));
        QVERIFY(hasOption(rtsp, "fflags", "nobuffer"));
        QVERIFY(hasOption(rtsp, "analyzeduration", "100000"));
        QVERIFY(hasOption(rtsp, "allowed_media_types", "video"));
        // RTSP options are for RTSP only; FFmpeg rejects unknown ones elsewhere.
        QVERIFY(!hasOption(QUrl::fromLocalFile("/tmp/x.ts"), "rtsp_transport", "tcp"));
    }

    void theLoginGoesOnlyIntoTheAddressFfmpegOpens() {
        const QUrl url("rtsp://10.0.0.5:8554/cam_1/sub");
        // FFmpeg splits the login at its first colon, so one in the
        // password is fine; "@" is encoded.
        QCOMPARE(LiveDecoder::openAddress(url, "restream", "s3:c@ret"),
                 QByteArray("rtsp://restream:s3:c%40ret@10.0.0.5:8554/cam_1/sub"));
        QCOMPARE(url.userInfo(), QString());
        QCOMPARE(LiveDecoder::openAddress(url, {}, {}), url.toEncoded());
        // A URL with its own login keeps it.
        QCOMPARE(LiveDecoder::openAddress(QUrl("rtsp://me:pw@h/x"), "restream", "s"),
                 QByteArray("rtsp://me:pw@h/x"));
    }

    void rtspsOpensLikeRtsp() {
        QVERIFY(hasOption(QUrl("rtsps://10.0.0.5:8322/cam_1/sub"), "allowed_media_types", "video"));
        QVERIFY(hasOption(QUrl("rtsps://10.0.0.5:8322/cam_1/sub"), "timeout", "10000000"));
    }

    void decodedFormatsMapToQtsOwn() {
        QCOMPARE(LiveDecoder::pixelFormatFor(AV_PIX_FMT_YUV420P), QVideoFrameFormat::Format_YUV420P);
        QCOMPARE(LiveDecoder::pixelFormatFor(AV_PIX_FMT_YUVJ420P), QVideoFrameFormat::Format_YUV420P);
        QCOMPARE(LiveDecoder::pixelFormatFor(AV_PIX_FMT_NV12), QVideoFrameFormat::Format_NV12);
        // Anything else is converted before it is shown.
        QCOMPARE(LiveDecoder::pixelFormatFor(AV_PIX_FMT_RGB24), QVideoFrameFormat::Format_Invalid);
    }

    void decodesAStreamIntoFramesQtCanShow() {
        QTemporaryDir dir;
        const QString clip = dir.filePath(QStringLiteral("clip.ts"));
        QVERIFY(writeClip(clip, 64, 48, 30));

        LiveDecoder decoder;
        QSignalSpy opened(&decoder, &LiveDecoder::opened);
        QSignalSpy keyframe(&decoder, &LiveDecoder::keyframe);
        QSignalSpy failed(&decoder, &LiveDecoder::failed);
        QVideoFrame shown;
        connect(&decoder, &LiveDecoder::frameReady, this, [&] { shown = decoder.takeFrame(); });
        decoder.start(QUrl::fromLocalFile(clip));

        QTRY_COMPARE(opened.count(), 1);
        QCOMPARE(opened.first().first().toBool(), false);
        QTRY_VERIFY(shown.isValid());
        QCOMPARE(keyframe.count(), 1);
        QCOMPARE(shown.size(), QSize(64, 48));
        QCOMPARE(shown.pixelFormat(), QVideoFrameFormat::Format_YUV420P);
        QVERIFY(shown.map(QVideoFrame::ReadOnly));
        QVERIFY(shown.bits(0) && shown.bytesPerLine(0) >= 64);
        shown.unmap();

        // A clip ends; a live stream that ends has failed.
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(failed.first().first().toString(), QStringLiteral("end of stream"));
        QVERIFY(!decoder.running());
    }

    void reportsAStreamThatCannotBeOpened() {
        LiveDecoder decoder;
        QSignalSpy failed(&decoder, &LiveDecoder::failed);
        decoder.start(QUrl::fromLocalFile(QStringLiteral("/nonexistent/clip.ts")));
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(failed.first().first().toString().startsWith(QStringLiteral("open:")));
    }

    void aStoppedDecoderStaysQuiet() {
        QTemporaryDir dir;
        const QString clip = dir.filePath(QStringLiteral("clip.ts"));
        QVERIFY(writeClip(clip, 64, 48, 30));

        LiveDecoder decoder;
        QSignalSpy frames(&decoder, &LiveDecoder::frameReady);
        QSignalSpy failed(&decoder, &LiveDecoder::failed);
        decoder.start(QUrl::fromLocalFile(clip));
        decoder.stop();
        QTest::qWait(300);
        QCOMPARE(frames.count(), 0);
        QCOMPARE(failed.count(), 0);
        LiveDecoder::stopAll(2000);
    }
};

QTEST_GUILESS_MAIN(TestLiveDecoder)
#include "tst_LiveDecoder.moc"
