// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "RecordingModel.h"
#include "RecordingPlayback.h"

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
