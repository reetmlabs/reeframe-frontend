// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "QtMultimediaVideoSink.h"

#include <QTest>

class TestVideoSink : public QObject {
    Q_OBJECT

  private slots:
    void silenceIsAStallOnlyOnceTheStreamIsOpen() {
        QCOMPARE(QtMultimediaVideoSink::silenceLimitMs(true, 5000), 5000);
        // Waiting for a keyframe and the stream analysis is not a stall.
        QCOMPARE(QtMultimediaVideoSink::silenceLimitMs(false, 5000),
                 QtMultimediaVideoSink::kOpenTimeoutMs);
        QVERIFY(QtMultimediaVideoSink::kOpenTimeoutMs > 4100 + 5000);
    }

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
