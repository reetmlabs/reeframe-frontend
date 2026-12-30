// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveTiming.h"

#include <QTest>

class TestLiveTiming : public QObject {
    Q_OBJECT

  private slots:
    void stepsFollowTheCameraFromDropToFirstFrame() {
        LiveTiming::begin("cam-a", "drop");
        LiveTiming::mark("cam-a", "start request");
        LiveTiming::bindUrl("rtsp://h/a", "cam-a");
        LiveTiming::markUrl("rtsp://h/a", "rtsp open");
        LiveTiming::finishUrl("rtsp://h/a", "first frame");
        QStringList steps;
        for (const QString& line : LiveTiming::recentForTest())
            steps << line.section(' ', 0, -2);
        QCOMPARE(steps, (QStringList{"cam-a drop", "cam-a start request", "cam-a rtsp open",
                                     "cam-a first frame"}));
    }

    void stepsOfAStartThatNeverBeganAreIgnored() {
        const int before = LiveTiming::recentForTest().size();
        LiveTiming::mark("cam-b", "start request");
        LiveTiming::bindUrl("rtsp://h/b", "cam-b");
        LiveTiming::markUrl("rtsp://h/b", "rtsp open");
        // A finished start logs nothing more.
        LiveTiming::markUrl("rtsp://h/a", "rtsp open");
        QCOMPARE(LiveTiming::recentForTest().size(), before);
    }
};

QTEST_GUILESS_MAIN(TestLiveTiming)
#include "tst_LiveTiming.moc"
