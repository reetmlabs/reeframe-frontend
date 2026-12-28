// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ExportJobs.h"
#include <QtTest>

// The parts of the Jobs list that need no server: durations in titles and
// adding a range from ISO instants.
class tst_ExportJobs : public QObject {
    Q_OBJECT

  private slots:
    void durationsReadNaturally() {
        QCOMPARE(ExportJobs::durationText(40'000), QStringLiteral("40 s"));
        QCOMPARE(ExportJobs::durationText(12 * 60'000 + 5'000), QStringLiteral("12 min"));
        QCOMPARE(ExportJobs::durationText(24 * 3'600'000LL), QStringLiteral("24 h"));
        QCOMPARE(ExportJobs::durationText(2 * 3'600'000LL + 5 * 60'000), QStringLiteral("2 h 5 min"));
    }

    void aRangeBecomesAJob() {
        ExportJobs jobs(nullptr, nullptr);
        jobs.addRange("cam-1", "Gate", "2026-07-23T00:00:00.000Z", "2026-07-24T00:00:00.000Z");
        QCOMPARE(jobs.rowCount(), 1);
        const QString title = jobs.data(jobs.index(0), ExportJobs::TitleRole).toString();
        QVERIFY2(title.startsWith("Gate, ") && title.endsWith("(24 h)"), qPrintable(title));
        // No site to ask, so it fails at once with a reason.
        QCOMPARE(jobs.data(jobs.index(0), ExportJobs::StateRole).toString(), QStringLiteral("failed"));
    }

    void anEmptyOrBackwardRangeIsIgnored() {
        ExportJobs jobs(nullptr, nullptr);
        jobs.addRange("", "Gate", "2026-07-23T00:00:00Z", "2026-07-24T00:00:00Z");
        jobs.addRange("cam-1", "Gate", "2026-07-24T00:00:00Z", "2026-07-23T00:00:00Z");
        jobs.addRange("cam-1", "Gate", "not a time", "");
        QCOMPARE(jobs.rowCount(), 0);
    }

    void anOpenSessionRunsUntilNow() {
        ExportJobs jobs(nullptr, nullptr);
        const QString start = QDateTime::currentDateTimeUtc().addSecs(-90).toString(Qt::ISODateWithMs);
        jobs.addRange("cam-1", "", start, "");
        QCOMPARE(jobs.rowCount(), 1);
        QVERIFY(jobs.data(jobs.index(0), ExportJobs::TitleRole).toString().startsWith("cam-1, "));
    }
};

QTEST_GUILESS_MAIN(tst_ExportJobs)
#include "tst_ExportJobs.moc"
