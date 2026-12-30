// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "RecordingModel.h"
#include "RecordingPlayback.h"
#include "TestClip.h"
#include "TimelineController.h"

#include <QFile>
#include <QTemporaryDir>

#include <QSignalSpy>
#include <QTest>

// RecordingPlayback against RecordingModel's signals: what it asks the
// site, and which answers it takes.
class TestRecordingPlayback : public QObject {
    Q_OBJECT

  private slots:
    void initTestCase() { qputenv("REEFRAME_HW_DECODE", "0"); }

    void asksForTheInstantOnlyWhileActive() {
        RecordingModel model(nullptr);
        RecordingPlayback playback;
        playback.setRecordings(&model);
        playback.setCameraId(QStringLiteral("cam"));
        playback.setInstant(QStringLiteral("2026-12-26T21:28:09.000Z"));
        QCOMPARE(playback.state(), QStringLiteral("idle"));
        playback.setActive(true);
        QCOMPARE(playback.state(), QStringLiteral("resolving"));
        playback.setActive(false);
        QCOMPARE(playback.state(), QStringLiteral("idle"));
    }

    void takesOnlyTheAnswerToTheLatestSeek() {
        RecordingModel model(nullptr);
        RecordingPlayback playback;
        playback.setRecordings(&model);
        playback.setCameraId(QStringLiteral("cam"));
        playback.setActive(true);
        playback.setInstant(QStringLiteral("2026-12-26T21:00:00.000Z"));
        playback.setInstant(QStringLiteral("2026-12-26T22:00:00.000Z"));
        emit model.playbackGap(QStringLiteral("cam"), {}, {},
                               QStringLiteral("2026-12-26T21:00:00.000Z"));
        QCOMPARE(playback.state(), QStringLiteral("resolving"));
        emit model.playbackGap(QStringLiteral("other"), {}, {},
                               QStringLiteral("2026-12-26T22:00:00.000Z"));
        QCOMPARE(playback.state(), QStringLiteral("resolving"));
        emit model.playbackGap(QStringLiteral("cam"), {}, {},
                               QStringLiteral("2026-12-26T22:00:00.000Z"));
        QCOMPARE(playback.state(), QStringLiteral("gap"));
    }

    void holdsThePlayheadAtASeekUntilThePictureComes() {
        RecordingModel model(nullptr);
        TimelineController timeline(nullptr);
        RecordingPlayback playback;
        playback.setRecordings(&model);
        playback.setTimeline(&timeline);
        playback.setCameraId(QStringLiteral("cam"));
        playback.setInstant(QStringLiteral("2026-12-26T22:00:00.000Z"));
        // Not on screen: nothing reported.
        QVERIFY(!timeline.videoInstant());
        playback.setActive(true);
        const qint64 asked =
            QDateTime::fromString(QStringLiteral("2026-12-26T22:00:00.000Z"), Qt::ISODateWithMs)
                .toMSecsSinceEpoch();
        QCOMPARE(timeline.videoInstant().value_or(0), asked);
        // A gap shows no picture, so the playhead runs on its own again.
        emit model.playbackGap(QStringLiteral("cam"), {}, {},
                               QStringLiteral("2026-12-26T22:00:00.000Z"));
        QVERIFY(!timeline.videoInstant());
        playback.setInstant(QStringLiteral("2026-12-26T22:05:00.000Z"));
        QVERIFY(timeline.videoInstant().has_value());
        playback.setActive(false);
        QVERIFY(!timeline.videoInstant());
    }

    void reportsTheInstantOfEachFrameShown() {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("clip.mp4"));
        QVERIFY(writeClip(path, 64, 48, 50)); // 5 s at 10 frames a second
        RecordingModel model(nullptr);
        TimelineController timeline(nullptr);
        RecordingPlayback playback;
        playback.setRecordings(&model);
        playback.setTimeline(&timeline);
        playback.setSourceForTest([path] { return std::make_unique<QFile>(path); });
        playback.setCameraId(QStringLiteral("cam"));
        playback.setActive(true);
        playback.setPlaying(true);
        playback.setRate(2);
        const QString at = QStringLiteral("2026-12-26T22:00:01.000Z");
        playback.setInstant(at);
        // The recording started a second before the instant asked.
        emit model.playbackResolved(QStringLiteral("cam"), QStringLiteral("rec"), QStringLiteral("/s"),
                                    1.0, at);
        const qint64 asked = QDateTime::fromString(at, Qt::ISODateWithMs).toMSecsSinceEpoch();
        QTRY_VERIFY(timeline.videoInstant().value_or(0) >= asked + 500);
        const qint64 first = *timeline.videoInstant();
        QTest::qWait(500);
        // At 2x, half a second moves the picture about a second.
        const qint64 moved = timeline.videoInstant().value_or(0) - first;
        QVERIFY2(moved >= 700 && moved <= 1300, qPrintable(QString::number(moved)));
        QVERIFY(timeline.videoInstant().value_or(0) <= asked + 4000);
    }

    void aRecordingNoSiteServesIsAnError() {
        RecordingModel model(nullptr);
        RecordingPlayback playback;
        playback.setRecordings(&model);
        playback.setCameraId(QStringLiteral("cam"));
        playback.setActive(true);
        playback.setInstant(QStringLiteral("2026-12-26T22:00:00.000Z"));
        emit model.playbackResolved(QStringLiteral("cam"), QStringLiteral("rec"),
                                    QStringLiteral("/recordings/rec/stream"), 4.4,
                                    QStringLiteral("2026-12-26T22:00:00.000Z"));
        QCOMPARE(playback.state(), QStringLiteral("error"));
    }
};

QTEST_GUILESS_MAIN(TestRecordingPlayback)
#include "tst_RecordingPlayback.moc"
