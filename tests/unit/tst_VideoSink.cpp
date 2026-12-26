// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveVideoSink.h"
#include "TestClip.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QVideoSink>

class TestVideoSink : public QObject {
    Q_OBJECT

  private slots:
    void silenceIsAStallOnlyOnceTheStreamIsOpen() {
        QCOMPARE(LiveVideoSink::silenceLimitMs(true, 5000), 5000);
        // Waiting for a keyframe and the stream analysis is not a stall.
        QCOMPARE(LiveVideoSink::silenceLimitMs(false, 5000),
                 LiveVideoSink::kOpenTimeoutMs);
        QVERIFY(LiveVideoSink::kOpenTimeoutMs > 4100 + 5000);
    }

    void failedOpensAreRetriedSoonThenLessOften() {
        QCOMPARE(LiveVideoSink::retryDelayMs(1), 100);
        QCOMPARE(LiveVideoSink::retryDelayMs(2), 200);
        QCOMPARE(LiveVideoSink::retryDelayMs(3), 400);
        QCOMPARE(LiveVideoSink::retryDelayMs(6), 3000);
        QCOMPARE(LiveVideoSink::retryDelayMs(50), 3000);
    }

    void showsDecodedFramesAndCountsAStreamThatEndsAsAStall() {
        qputenv("REEFRAME_HW_DECODE", "0");
        QTemporaryDir dir;
        const QString clip = dir.filePath(QStringLiteral("clip.ts"));
        QVERIFY(writeClip(clip, 64, 48, 30));

        QVideoSink output;
        LiveVideoSink sink;
        sink.setVideoOutput(&output);
        QSignalSpy connected(&sink, &LiveVideoSink::connectedChanged);
        QSignalSpy stalled(&sink, &LiveVideoSink::stalled);
        sink.open(QUrl::fromLocalFile(clip).toString());
        QVERIFY(!sink.connected());

        // The clip plays in a moment: connected once a frame is on screen,
        // then the end of the stream is a stall.
        QTRY_COMPARE(stalled.count(), 1);
        QCOMPARE(connected.count(), 2);
        QVERIFY(!sink.connected());
        QCOMPARE(output.videoFrame().size(), QSize(64, 48));

        sink.close();
        QVERIFY(!output.videoFrame().isValid());
        LiveDecoder::stopAll(2000);
    }
};

QTEST_GUILESS_MAIN(TestVideoSink)
#include "tst_VideoSink.moc"
