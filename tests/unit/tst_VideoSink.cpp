// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "QtMultimediaVideoSink.h"

#include <QTest>

class TestVideoSink : public QObject {
    Q_OBJECT

  private slots:
    void failedOpensAreRetriedSoonThenLessOften() {
        QCOMPARE(QtMultimediaVideoSink::retryDelayMs(1), 100);
        QCOMPARE(QtMultimediaVideoSink::retryDelayMs(2), 200);
        QCOMPARE(QtMultimediaVideoSink::retryDelayMs(3), 400);
        QCOMPARE(QtMultimediaVideoSink::retryDelayMs(6), 3000);
        QCOMPARE(QtMultimediaVideoSink::retryDelayMs(50), 3000);
    }
};

QTEST_GUILESS_MAIN(TestVideoSink)
#include "tst_VideoSink.moc"
