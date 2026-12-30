// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "RecordingDecoder.h"
#include "TestClip.h"

#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

// The clip: 50 frames at 10 a second, 4.9 s long by its header. Its last
// packet decodes to nothing (FFmpeg's own tools show the same), so the last
// frame is at 4.8 s.
constexpr qint64 kLastFrame = 4800;
class TestRecordingDecoder : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    QString m_clip;

    RecordingDecoder::Source clip() const {
        const QString path = m_clip;
        return [path] { return std::make_unique<QFile>(path); };
    }

    // The position of the next frame shown; frames shown before are dropped
    // first when fresh is true.
    static qint64 nextFrame(RecordingDecoder& decoder, bool fresh = false) {
        if (fresh)
            decoder.takeFrame();
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 3000) {
            if (decoder.takeFrame().isValid())
                return decoder.positionMs();
            QTest::qWait(5);
        }
        return -1;
    }

  private slots:
    void initTestCase() {
        // The same frames on every machine, unless a real recording is given
        // (see seeksThroughARealRecording).
        if (qEnvironmentVariableIsEmpty("REEFRAME_TEST_RECORDING"))
            qputenv("REEFRAME_HW_DECODE", "0");
        m_clip = m_dir.filePath(QStringLiteral("clip.mp4"));
        QVERIFY(writeClip(m_clip, 64, 48, 50));
    }

    void opensAtTheStartPositionAndHoldsTheFrameWhilePaused() {
        RecordingDecoder decoder;
        QSignalSpy opened(&decoder, &RecordingDecoder::opened);
        decoder.open(clip(), 2000, false, 1);
        QCOMPARE(nextFrame(decoder), 2000);
        QTRY_COMPARE(opened.size(), 1);
        QCOMPARE(opened.first().at(0).toLongLong(), 4900);
        // Software, unless a real recording turned GPU decoding on.
        if (qEnvironmentVariableIsEmpty("REEFRAME_TEST_RECORDING"))
            QCOMPARE(opened.first().at(1).toBool(), false);

        QSignalSpy frames(&decoder, &RecordingDecoder::frameReady);
        QTest::qWait(300);
        QCOMPARE(frames.size(), 0);
    }

    void aPositionPastTheEndShowsTheLastFrame() {
        RecordingDecoder decoder;
        decoder.open(clip(), 60000, false, 1);
        QCOMPARE(nextFrame(decoder), kLastFrame);
        decoder.seek(4890);
        QCOMPARE(nextFrame(decoder, true), kLastFrame);
        decoder.seek(2000);
        QCOMPARE(nextFrame(decoder, true), 2000);
    }

    void seeksBetweenKeyframesLandOnTheFrameAsked() {
        RecordingDecoder decoder;
        decoder.open(clip(), 0, false, 1);
        QCOMPARE(nextFrame(decoder), 0);
        // Keyframes are every 0.5 s; 3.3 s is decoded from the one at 3.0 s.
        decoder.seek(3300);
        QCOMPARE(nextFrame(decoder, true), 3300);
        decoder.seek(1200);
        QCOMPARE(nextFrame(decoder, true), 1200);
    }

    void playsAtTheRateAskedAndEndsOnTheLastFrame() {
        RecordingDecoder decoder;
        QSignalSpy ended(&decoder, &RecordingDecoder::ended);
        QElapsedTimer timer;
        timer.start();
        decoder.open(clip(), 4000, true, 2);
        QVERIFY(ended.wait(3000));
        decoder.takeFrame();
        QCOMPARE(decoder.positionMs(), kLastFrame);
        // 0.8 s of video at twice the speed takes about 0.4 s.
        QVERIFY2(timer.elapsed() >= 350, qPrintable(QString::number(timer.elapsed())));
    }

    void pausingStopsThePicture() {
        RecordingDecoder decoder;
        decoder.open(clip(), 0, true, 1);
        QVERIFY(nextFrame(decoder) >= 0);
        decoder.setPlaying(false);
        QTest::qWait(150);
        decoder.takeFrame();
        const qint64 held = decoder.positionMs();
        QTest::qWait(400);
        decoder.takeFrame();
        QCOMPARE(decoder.positionMs(), held);
    }

    void aDecoderErrorReopensAtTheSamePositionThenGoesToSoftware() {
        RecordingDecoder decoder;
        QList<qint64> shown;
        connect(&decoder, &RecordingDecoder::frameReady, this, [&] {
            if (decoder.takeFrame().isValid())
                shown.append(decoder.positionMs());
        });
        QSignalSpy recovered(&decoder, &RecordingDecoder::recovered);
        decoder.open(clip(), 1000, true, 2);
        QTRY_VERIFY(!shown.isEmpty());
        QCOMPARE(shown.first(), 1000);

        RecordingDecoder::failNextFramesForTest(1);
        QVERIFY(recovered.wait(2000));
        const int atFirst = shown.size();
        QTRY_VERIFY(shown.size() > atFirst + 2);

        RecordingDecoder::failNextFramesForTest(1);
        QVERIFY(recovered.wait(2000));
        QCOMPARE(recovered.size(), 2);
        // The second error in the same file leaves it in software.
        QCOMPARE(recovered.last().at(0).toBool(), false);
        const int atSecond = shown.size();
        QTRY_VERIFY(shown.size() > atSecond + 2);

        // The picture went on from where it was: never back, and nothing
        // lost but the failed frames.
        for (int i = 1; i < shown.size(); ++i) {
            QVERIFY2(shown.at(i) > shown.at(i - 1), qPrintable(QString::number(shown.at(i))));
            QVERIFY2(shown.at(i) - shown.at(i - 1) <= 300, qPrintable(QString::number(shown.at(i))));
        }
        QVERIFY(decoder.running());
    }

    // REEFRAME_TEST_RECORDING=<file.mp4> plays a real recording on the GPU
    // where there is one: many seeks, each must show a frame where asked.
    void seeksThroughARealRecording() {
        const QString path = qEnvironmentVariable("REEFRAME_TEST_RECORDING");
        if (path.isEmpty())
            QSKIP("set REEFRAME_TEST_RECORDING to a recorded MP4");
        RecordingDecoder decoder;
        QSignalSpy opened(&decoder, &RecordingDecoder::opened);
        QSignalSpy recovered(&decoder, &RecordingDecoder::recovered);
        QSignalSpy failed(&decoder, &RecordingDecoder::failed);
        decoder.open([path] { return std::make_unique<QFile>(path); }, 0, false, 1);
        const qint64 first = nextFrame(decoder);
        QVERIFY2(first >= 0, failed.isEmpty() ? "no frame" : qPrintable(failed.first().at(0).toString()));
        QTRY_COMPARE(opened.size(), 1);
        const qint64 duration = opened.first().at(0).toLongLong();
        qInfo() << "duration" << duration << "hardware" << opened.first().at(1).toBool();
        QList<qint64> targets;
        for (qint64 t = 0; t < duration + 5000; t += 2300)
            targets << t;
        for (qint64 t = duration - 6000; t < duration + 2000; t += 250)
            targets << t;
        for (const qint64 t : targets) {
            decoder.seek(t);
            const qint64 at = nextFrame(decoder, true);
            QVERIFY2(at >= 0, qPrintable(QStringLiteral("no frame after a seek to %1").arg(t)));
            QVERIFY2(at <= duration, qPrintable(QString::number(at)));
            QVERIFY2(qAbs(at - qMin(t, duration)) <= 300 || t > duration - 300,
                     qPrintable(QStringLiteral("%1 for %2").arg(at).arg(t)));
        }
        // Then play through a stretch at 8x.
        decoder.seek(duration / 2);
        decoder.setRate(8);
        decoder.setPlaying(true);
        QTest::qWait(4000);
        decoder.takeFrame();
        qInfo() << "after 4 s at 8x" << decoder.positionMs() - duration / 2 << "ms of video,"
                << recovered.size() << "recoveries";
        QVERIFY(decoder.positionMs() > duration / 2 + 4000);
    }

    void fastPlaybackAndRepeatedErrorsDecodeInSoftware() {
        QVERIFY(RecordingDecoder::usesGpu(0, 1));
        QVERIFY(RecordingDecoder::usesGpu(0, 2));
        QVERIFY(!RecordingDecoder::usesGpu(0, 4));
        QVERIFY(!RecordingDecoder::usesGpu(0, 16));
        QVERIFY(RecordingDecoder::usesGpu(1, 1));
        QVERIFY(!RecordingDecoder::usesGpu(2, 1));
    }

    // With a real recording on a machine with VA-API: 8x moves the file to
    // software and 1x back to the GPU, and the picture goes on forward.
    void aRealRecordingSwitchesToSoftwareAtHighRates() {
        const QString path = qEnvironmentVariable("REEFRAME_TEST_RECORDING");
        if (path.isEmpty())
            QSKIP("set REEFRAME_TEST_RECORDING to a recorded MP4");
        RecordingDecoder decoder;
        QList<qint64> shown;
        connect(&decoder, &RecordingDecoder::frameReady, this, [&] {
            if (decoder.takeFrame().isValid())
                shown.append(decoder.positionMs());
        });
        QSignalSpy opened(&decoder, &RecordingDecoder::opened);
        QSignalSpy switched(&decoder, &RecordingDecoder::switched);
        decoder.open([path] { return std::make_unique<QFile>(path); }, 0, true, 1);
        QTRY_COMPARE(opened.size(), 1);
        if (!opened.first().at(1).toBool())
            QSKIP("no GPU decoding on this machine");
        QTRY_VERIFY(shown.size() > 5);
        decoder.setRate(8);
        QVERIFY(switched.wait(2000));
        QCOMPARE(switched.last().at(0).toBool(), false);
        const int atSwitch = shown.size();
        QTRY_VERIFY(shown.size() > atSwitch + 5);
        decoder.setRate(1);
        QVERIFY(switched.wait(2000));
        QCOMPARE(switched.last().at(0).toBool(), true);
        const int atBack = shown.size();
        QTRY_VERIFY(shown.size() > atBack + 5);
        decoder.setRate(2);
        QTest::qWait(300);
        QCOMPARE(switched.size(), 2);
        // A seek and a new rate together: the seek is kept.
        decoder.setPlaying(false);
        decoder.seek(10000);
        decoder.setRate(8);
        QVERIFY(switched.wait(2000));
        QTRY_VERIFY(qAbs(decoder.positionMs() - 10000) <= 300);
        shown.clear();
        decoder.setPlaying(true);
        QTRY_VERIFY(shown.size() > 5);
        for (int i = 1; i < shown.size(); ++i)
            QVERIFY2(shown.at(i) > shown.at(i - 1), qPrintable(QString::number(shown.at(i))));
    }

    void anUnreadableFileFails() {
        RecordingDecoder decoder;
        QSignalSpy failed(&decoder, &RecordingDecoder::failed);
        const QString missing = m_dir.filePath(QStringLiteral("missing.mp4"));
        decoder.open([missing] { return std::make_unique<QFile>(missing); }, 0, false, 1);
        QVERIFY(failed.wait(2000));
        QVERIFY(!decoder.running());
    }

    void aStoppedDecoderStaysQuiet() {
        RecordingDecoder decoder;
        QSignalSpy frames(&decoder, &RecordingDecoder::frameReady);
        decoder.open(clip(), 0, true, 1);
        decoder.stop();
        QTest::qWait(300);
        QCOMPARE(frames.size(), 0);
    }
};

QTEST_GUILESS_MAIN(TestRecordingDecoder)
#include "tst_RecordingDecoder.moc"
