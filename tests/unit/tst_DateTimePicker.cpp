// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "DateTimePickerModel.h"
#include "TimeRangePickerModel.h"

#include <QLocale>
#include <QSignalSpy>
#include <QTest>
#include <QTimeZone>

namespace {
const QByteArray kZone = "Europe/Berlin";
// Saturday 26 December 2026, 14:05:30 in Berlin.
QDateTime berlin(int day, int h, int m, int s = 0) {
    return QDateTime(QDate(2026, 12, day), QTime(h, m, s), QTimeZone(kZone));
}
}  // namespace

class TestDateTimePicker : public QObject {
    Q_OBJECT

    static void setUp(DateTimePickerModel& p) {
        p.setTimeZone(QString::fromLatin1(kZone));
        p.setNowForTest(berlin(26, 14, 5, 30));
        p.setLatest(berlin(26, 14, 5, 30).toMSecsSinceEpoch());
        p.reset();
    }

  private slots:
    void initTestCase() { QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedKingdom)); }

    void opensOnNowInTheSitesZone() {
        DateTimePickerModel p;
        setUp(p);
        QCOMPARE(p.selectedKey(), QStringLiteral("2026-12-26"));
        QCOMPARE(p.hourText(), QStringLiteral("14"));
        QCOMPARE(p.minuteText(), QStringLiteral("05"));
        QCOMPARE(p.secondText(), QStringLiteral("30"));
        QCOMPARE(p.zoneText(), QStringLiteral("CET"));
        QCOMPARE(p.zoneName(), QStringLiteral("Europe/Berlin"));
        QCOMPARE(p.monthTitle(), QStringLiteral("December 2026"));
        QCOMPARE(p.valueText(), QStringLiteral("Sat 26 Dec 2026, 14:05:30 CET"));
        QVERIFY(p.canApply());
    }

    void theGridStartsOnTheLocalesFirstWeekday() {
        DateTimePickerModel p;
        setUp(p);
        QCOMPARE(p.weekdays().first(), QStringLiteral("Mon"));
        const QVariantList days = p.dayList();
        QCOMPARE(days.size(), 42);
        // 1 December 2026 is a Tuesday: Monday 30 November comes first.
        QCOMPARE(p.firstKey(), QStringLiteral("2026-11-30"));
        QCOMPARE(days.first().toMap().value("inMonth").toBool(), false);
        const QVariantMap today = days.at(26).toMap();
        QCOMPARE(today.value("key").toString(), QStringLiteral("2026-12-26"));
        QVERIFY(today.value("today").toBool());
        QVERIFY(today.value("selected").toBool());
        QVERIFY(!days.at(27).toMap().value("enabled").toBool());
        QVERIFY(!p.canNextMonth());
    }

    void recordedDaysAreMarkedAndNamed() {
        DateTimePickerModel p;
        setUp(p);
        p.setRecordedDays({QStringLiteral("2026-12-24")});
        const QVariantMap day = p.dayList().at(24).toMap();
        QVERIFY(day.value("recorded").toBool());
        QCOMPARE(day.value("name").toString(),
                 QStringLiteral("Thursday 24 December 2026, has recordings"));
        QVERIFY(!p.dayList().at(25).toMap().value("recorded").toBool());
    }

    void keysMoveTheDayAndTurnTheMonth() {
        DateTimePickerModel p;
        setUp(p);
        QSignalSpy view(&p, &DateTimePickerModel::viewChanged);
        p.moveDay(-7);
        QCOMPARE(p.selectedKey(), QStringLiteral("2026-12-19"));
        p.moveDay(-19);
        QCOMPARE(p.selectedKey(), QStringLiteral("2026-11-30"));
        QCOMPARE(p.monthTitle(), QStringLiteral("November 2026"));
        p.shiftMonth(-1);
        QCOMPARE(p.selectedKey(), QStringLiteral("2026-10-30"));
        // Never past the latest day.
        p.shiftMonth(3);
        QCOMPARE(p.selectedKey(), QStringLiteral("2026-12-26"));
        p.moveDay(1);
        QCOMPARE(p.selectedKey(), QStringLiteral("2026-12-26"));
        QVERIFY(view.count() >= 4);
    }

    void aFutureDayCannotBeSelected() {
        DateTimePickerModel p;
        setUp(p);
        p.selectDay(QStringLiteral("2026-12-27"));
        QCOMPARE(p.selectedKey(), QStringLiteral("2026-12-26"));
        p.selectDay(QStringLiteral("2026-12-02"));
        QCOMPARE(p.selectedKey(), QStringLiteral("2026-12-02"));
    }

    void fieldsStepWrapAndIgnoreNonsense() {
        DateTimePickerModel p;
        setUp(p);
        p.setHour(23);
        p.step(DateTimePickerModel::Field::Hour, 1);
        QCOMPARE(p.hour(), 0);
        p.step(DateTimePickerModel::Field::Minute, -6);
        QCOMPARE(p.minute(), 59);
        p.setFieldText(DateTimePickerModel::Field::Second, QStringLiteral("7"));
        QCOMPARE(p.secondText(), QStringLiteral("07"));
        QSignalSpy changed(&p, &DateTimePickerModel::changed);
        p.setFieldText(DateTimePickerModel::Field::Hour, QStringLiteral("24"));
        QCOMPARE(p.hour(), 0);
        QCOMPARE(changed.count(), 1);
    }

    void aLaterTimeTodayIsStillToCome() {
        DateTimePickerModel p;
        setUp(p);
        QSignalSpy accepted(&p, &DateTimePickerModel::accepted);
        p.setHour(15);
        QVERIFY(!p.canApply());
        QCOMPARE(p.error(), QStringLiteral("That time is still to come"));
        QVERIFY(!p.apply());
        p.setHour(9);
        QVERIFY(p.apply());
        QCOMPARE(accepted.count(), 1);
        QCOMPARE(accepted.first().first().toLongLong(), berlin(26, 9, 5, 30).toMSecsSinceEpoch());
    }

    void quickPicks() {
        DateTimePickerModel p;
        setUp(p);
        QCOMPARE(p.quickPicks().size(), 4);
        p.pick(QStringLiteral("hourAgo"));
        QCOMPARE(p.value(), berlin(26, 13, 5, 30).toMSecsSinceEpoch());
        p.pick(QStringLiteral("morning"));
        QCOMPARE(p.value(), berlin(26, 8, 0).toMSecsSinceEpoch());
        p.setHour(16);
        p.pick(QStringLiteral("yesterday"));
        QCOMPARE(p.value(), berlin(25, 16, 0).toMSecsSinceEpoch());
        p.pick(QStringLiteral("now"));
        QCOMPARE(p.value(), berlin(26, 14, 5, 30).toMSecsSinceEpoch());
    }

    void thisMorningWaitsUntilEight() {
        DateTimePickerModel p;
        setUp(p);
        p.setNowForTest(berlin(26, 7, 0));
        QVERIFY(!p.quickPicks().at(1).toMap().value("enabled").toBool());
    }

    void anotherZoneKeepsTheMoment() {
        DateTimePickerModel p;
        setUp(p);
        const qint64 before = p.value();
        p.setTimeZone(QStringLiteral("America/New_York"));
        QCOMPARE(p.value(), before);
        QCOMPARE(p.hourText(), QStringLiteral("08"));
        QCOMPARE(p.zoneText(), QStringLiteral("EST"));
    }

    void rangePresets() {
        TimeRangePickerModel r;
        r.setTimeZone(QString::fromLatin1(kZone));
        r.setNowForTest(berlin(26, 14, 0));
        QCOMPARE(r.preset(), QStringLiteral("last24h"));
        QCOMPARE(r.rangeText(), QStringLiteral("Last 24 hours"));
        r.choose(QStringLiteral("today"));
        QCOMPARE(r.start(), berlin(26, 0, 0).toMSecsSinceEpoch());
        QCOMPARE(r.end(), berlin(26, 14, 0).toMSecsSinceEpoch());
        r.choose(QStringLiteral("yesterday"));
        QCOMPARE(r.start(), berlin(25, 0, 0).toMSecsSinceEpoch());
        QCOMPARE(r.end(), berlin(26, 0, 0).toMSecsSinceEpoch());
        QSignalSpy applied(&r, &TimeRangePickerModel::applied);
        QVERIFY(r.apply());
        QCOMPARE(applied.count(), 1);
    }

    void aCustomRangeStartsFromThePresetAndNeedsItsEndLater() {
        TimeRangePickerModel r;
        r.setTimeZone(QString::fromLatin1(kZone));
        r.setNowForTest(berlin(26, 14, 0));
        r.choose(QStringLiteral("last1h"));
        r.choose(QStringLiteral("custom"));
        QVERIFY(r.custom());
        QCOMPARE(r.start(), berlin(26, 13, 0).toMSecsSinceEpoch());
        QCOMPARE(r.end(), berlin(26, 14, 0).toMSecsSinceEpoch());
        QCOMPARE(r.rangeText(), QStringLiteral("26 Dec 13:00 to 26 Dec 14:00 CET"));
        r.to()->setHour(12);
        QVERIFY(!r.canApply());
        QCOMPARE(r.error(), QStringLiteral("The end must come after the start"));
        r.from()->selectDay(QStringLiteral("2026-12-24"));
        QVERIFY(r.canApply());
    }
};

QTEST_GUILESS_MAIN(TestDateTimePicker)
#include "tst_DateTimePicker.moc"
