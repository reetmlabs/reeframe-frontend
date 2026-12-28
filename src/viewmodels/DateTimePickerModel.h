// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QAbstractListModel>
#include <QDate>
#include <QDateTime>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTime>
#include <QTimeZone>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class DateTimePickerModel;

// The 42 cells of the calendar's month grid. The rows never change, so a
// new month or selection updates the delegates in place.
class CalendarDays : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS

  public:
    enum Role { KeyRole = Qt::UserRole + 1, DayRole, InMonthRole, TodayRole, SelectedRole,
                RecordedRole, EnabledRole, NameRole,
                // "enabled" again, for delegates whose own enabled it would shadow.
                PickableRole };
    explicit CalendarDays(DateTimePickerModel* picker);
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void refresh();

  private:
    DateTimePickerModel* m_picker;
};

// One moment picked in a time zone: a month calendar that marks the days
// with recordings, hour, minute and second fields, and quick picks. The
// picker QML parts (MonthCalendar, TimeFields) only lay out what this gives
// and forward clicks and keys. TimeRangePickerModel uses two of these.
class DateTimePickerModel : public QObject {
    Q_OBJECT
    QML_ELEMENT

    // IANA name of the zone the picked time is read in; "" is this computer's.
    Q_PROPERTY(QString timeZone READ timeZone WRITE setTimeZone NOTIFY changed)
    // "CET", shown next to the time, and the full name for its tooltip.
    Q_PROPERTY(QString zoneText READ zoneText NOTIFY changed)
    Q_PROPERTY(QString zoneName READ zoneName NOTIFY changed)
    // Nothing after this moment can be picked (ms since epoch); 0 means no limit.
    Q_PROPERTY(qint64 latest READ latest WRITE setLatest NOTIFY changed)
    // The picked moment, ms since epoch.
    Q_PROPERTY(qint64 value READ value WRITE setValue NOTIFY changed)
    // Days ("yyyy-MM-dd") that hold recordings, marked in the calendar.
    Q_PROPERTY(QStringList recordedDays READ recordedDays WRITE setRecordedDays NOTIFY viewChanged)

    Q_PROPERTY(int hour READ hour WRITE setHour NOTIFY changed)
    Q_PROPERTY(int minute READ minute WRITE setMinute NOTIFY changed)
    Q_PROPERTY(int second READ second WRITE setSecond NOTIFY changed)
    // Two digits each, for the fields.
    Q_PROPERTY(QString hourText READ hourText NOTIFY changed)
    Q_PROPERTY(QString minuteText READ minuteText NOTIFY changed)
    Q_PROPERTY(QString secondText READ secondText NOTIFY changed)

    // The calendar: "December 2026", weekday headers in the locale's order,
    // and 42 cells with roles key, day, inMonth, today, selected, recorded,
    // enabled and name.
    Q_PROPERTY(QString monthTitle READ monthTitle NOTIFY viewChanged)
    Q_PROPERTY(QStringList weekdays READ weekdays CONSTANT)
    Q_PROPERTY(CalendarDays* days READ days CONSTANT)
    Q_PROPERTY(bool canNextMonth READ canNextMonth NOTIFY viewChanged)
    // The first and last day the calendar shows, for asking which have recordings.
    Q_PROPERTY(QString firstKey READ firstKey NOTIFY viewChanged)
    Q_PROPERTY(QString lastKey READ lastKey NOTIFY viewChanged)
    Q_PROPERTY(QString selectedKey READ selectedKey NOTIFY changed)
    // The selected day for screen readers: "Saturday 26 December 2026, has recordings".
    Q_PROPERTY(QString selectedDayName READ selectedDayName NOTIFY viewChanged)

    // [{id, label, enabled}]: 1 h ago, this morning 08:00, yesterday, now.
    // Checked against the clock when the picker opens (reset).
    Q_PROPERTY(QVariantList quickPicks READ quickPicks NOTIFY quickPicksChanged)
    // "Sat 26 Dec 2026, 14:05:00 CET", and "26 Dec 14:05" where room is short.
    Q_PROPERTY(QString valueText READ valueText NOTIFY changed)
    Q_PROPERTY(QString shortText READ shortText NOTIFY changed)
    // Why the picked moment can't be used, "" when it can.
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool canApply READ canApply NOTIFY changed)

  public:
    explicit DateTimePickerModel(QObject* parent = nullptr);

    enum class Field { Hour, Minute, Second };
    Q_ENUM(Field)

    QString timeZone() const { return m_zoneId; }
    void setTimeZone(const QString& zone);
    QString zoneText() const;
    QString zoneName() const;
    qint64 latest() const { return m_latest; }
    void setLatest(qint64 ms);
    qint64 value() const;
    void setValue(qint64 ms);
    QStringList recordedDays() const { return m_recorded; }
    void setRecordedDays(const QStringList& days);

    int hour() const { return m_time.hour(); }
    int minute() const { return m_time.minute(); }
    int second() const { return m_time.second(); }
    void setHour(int h) { setTime(h, minute(), second()); }
    void setMinute(int m) { setTime(hour(), m, second()); }
    void setSecond(int s) { setTime(hour(), minute(), s); }
    QString hourText() const { return twoDigits(hour()); }
    QString minuteText() const { return twoDigits(minute()); }
    QString secondText() const { return twoDigits(second()); }

    QString monthTitle() const;
    QStringList weekdays() const;
    CalendarDays* days() const { return m_days; }
    // The cells as maps, for the tests.
    QVariantList dayList() const;
    QVariantMap dayAt(int index) const;
    QVariant dayData(int index, int role) const;
    bool canNextMonth() const;
    QString firstKey() const { return gridStart().toString(Qt::ISODate); }
    QString lastKey() const { return gridStart().addDays(41).toString(Qt::ISODate); }
    QString selectedKey() const { return m_date.toString(Qt::ISODate); }
    QString selectedDayName() const { return dayName(m_date); }
    QVariantList quickPicks() const;
    QString valueText() const;
    QString shortText() const;
    QString error() const;
    bool canApply() const { return error().isEmpty(); }

    QDate date() const { return m_date; }
    QDate viewMonth() const { return m_view; }
    QTimeZone zone() const;

    // Shows ms (now when 0) and its month, as when the picker opens.
    Q_INVOKABLE void reset(qint64 ms = 0);
    Q_INVOKABLE void selectDay(const QString& key);
    // Arrow keys: moves the selected day, turning the month when needed.
    Q_INVOKABLE void moveDay(int days);
    // Page Up / Page Down and the month arrows; keeps the day where it can.
    Q_INVOKABLE void shiftMonth(int months);
    Q_INVOKABLE void pick(const QString& id);
    // Up and Down in a field; wraps round (23 to 00).
    Q_INVOKABLE void step(Field field, int delta);
    // A typed field; text that isn't a number in range is ignored.
    Q_INVOKABLE void setFieldText(Field field, const QString& text);
    // Emits accepted when the moment can be used.
    Q_INVOKABLE bool apply();

    // Test seam: the clock stops at this time.
    void setNowForTest(const QDateTime& now) {
        m_nowOverride = now;
        emit changed();
        emit viewChanged();
        emit quickPicksChanged();
    }

    static QString twoDigits(int n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); }

  signals:
    void changed();
    void viewChanged();
    void quickPicksChanged();
    void accepted(qint64 ms);

  private:
    QDateTime now() const;
    QDate today() const;
    QDate latestDate() const;
    QDate gridStart() const;
    QString dayName(const QDate& day) const;
    void setTime(int h, int m, int s);
    void setDate(const QDate& day);

    CalendarDays* m_days;
    QString m_zoneId;
    qint64 m_latest = 0;
    QDate m_date;
    QTime m_time{0, 0, 0};
    QDate m_view;  // The 1st of the month shown.
    QStringList m_recorded;
    QSet<QString> m_recordedSet;
    QDateTime m_nowOverride;
};
