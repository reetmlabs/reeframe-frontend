// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "DateTimePickerModel.h"

#include <QLocale>
#include <algorithm>
#include <QVariantMap>

namespace {
constexpr qint64 kHourMs = 3600 * 1000;
constexpr int kMorningHour = 8;
}  // namespace

CalendarDays::CalendarDays(DateTimePickerModel* picker)
    : QAbstractListModel(picker), m_picker(picker) {}

int CalendarDays::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : 42; }

QVariant CalendarDays::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= 42)
        return {};
    return m_picker->dayData(index.row(), role);
}

QHash<int, QByteArray> CalendarDays::roleNames() const {
    return {{KeyRole, "key"},           {DayRole, "day"},         {InMonthRole, "inMonth"},
            {TodayRole, "today"},       {SelectedRole, "selected"}, {RecordedRole, "recorded"},
            {EnabledRole, "enabled"},   {NameRole, "name"},         {PickableRole, "pickable"}};
}

void CalendarDays::refresh() { emit dataChanged(index(0), index(41)); }

DateTimePickerModel::DateTimePickerModel(QObject* parent)
    : QObject(parent), m_days(new CalendarDays(this)) {
    connect(this, &DateTimePickerModel::viewChanged, m_days, &CalendarDays::refresh);
    reset();
}

QTimeZone DateTimePickerModel::zone() const {
    if (!m_zoneId.isEmpty()) {
        const QTimeZone tz(m_zoneId.toUtf8());
        if (tz.isValid())
            return tz;
    }
    return QTimeZone::systemTimeZone();
}

void DateTimePickerModel::setTimeZone(const QString& zoneId) {
    if (zoneId == m_zoneId)
        return;
    // The same moment stays picked; its day and time follow the new zone.
    const qint64 ms = value();
    m_zoneId = zoneId;
    setValue(ms);
    emit changed();
    emit viewChanged();
}

QString DateTimePickerModel::zoneText() const {
    const QTimeZone tz = zone();
    const QDateTime at = QDateTime(m_date, m_time, tz);
    const QString abbr = tz.abbreviation(at);
    return abbr.isEmpty() ? tz.displayName(at, QTimeZone::OffsetName) : abbr;
}

QString DateTimePickerModel::zoneName() const { return QString::fromUtf8(zone().id()); }

void DateTimePickerModel::setLatest(qint64 ms) {
    if (ms == m_latest)
        return;
    m_latest = ms;
    emit changed();
    emit viewChanged();
}

qint64 DateTimePickerModel::value() const {
    return QDateTime(m_date, m_time, zone()).toMSecsSinceEpoch();
}

void DateTimePickerModel::setValue(qint64 ms) {
    const QDateTime at = QDateTime::fromMSecsSinceEpoch(ms, zone());
    const QTime t(at.time().hour(), at.time().minute(), at.time().second());
    if (at.date() == m_date && t == m_time)
        return;
    m_time = t;
    setDate(at.date());
    emit changed();
}

void DateTimePickerModel::setRecordedDays(const QStringList& days) {
    if (days == m_recorded)
        return;
    m_recorded = days;
    m_recordedSet = QSet<QString>(days.cbegin(), days.cend());
    emit viewChanged();
}

void DateTimePickerModel::setTime(int h, int m, int s) {
    const QTime t(h, m, s);
    if (!t.isValid() || t == m_time)
        return;
    m_time = t;
    emit changed();
}

void DateTimePickerModel::setDate(const QDate& day) {
    if (!day.isValid())
        return;
    const bool dayChanged = day != m_date;
    m_date = day;
    const QDate month(day.year(), day.month(), 1);
    if (!dayChanged && month == m_view)
        return;
    m_view = month;
    emit changed();
    emit viewChanged();
}

QDateTime DateTimePickerModel::now() const {
    return (m_nowOverride.isValid() ? m_nowOverride : QDateTime::currentDateTimeUtc())
        .toTimeZone(zone());
}

QDate DateTimePickerModel::today() const { return now().date(); }

QDate DateTimePickerModel::latestDate() const {
    return m_latest > 0 ? QDateTime::fromMSecsSinceEpoch(m_latest, zone()).date() : QDate();
}

QDate DateTimePickerModel::gridStart() const {
    // The week holding the 1st, from the locale's first weekday.
    const int first = int(QLocale().firstDayOfWeek());
    const int back = (m_view.dayOfWeek() - first + 7) % 7;
    return m_view.addDays(-back);
}

QString DateTimePickerModel::monthTitle() const {
    return QLocale().standaloneMonthName(m_view.month()) + QLatin1Char(' ') +
           QString::number(m_view.year());
}

QStringList DateTimePickerModel::weekdays() const {
    QStringList out;
    const QLocale locale;
    const int first = int(locale.firstDayOfWeek());
    for (int i = 0; i < 7; ++i)
        out << locale.standaloneDayName((first - 1 + i) % 7 + 1, QLocale::ShortFormat);
    return out;
}

QString DateTimePickerModel::dayName(const QDate& day) const {
    QString name = QLocale().toString(day, QStringLiteral("dddd d MMMM yyyy"));
    if (day == today())
        name += tr(", today");
    if (m_recordedSet.contains(day.toString(Qt::ISODate)))
        name += tr(", has recordings");
    return name;
}

QVariant DateTimePickerModel::dayData(int index, int role) const {
    const QDate d = gridStart().addDays(index);
    switch (role) {
    case CalendarDays::KeyRole: return d.toString(Qt::ISODate);
    case CalendarDays::DayRole: return d.day();
    case CalendarDays::InMonthRole: return d.month() == m_view.month();
    case CalendarDays::TodayRole: return d == today();
    case CalendarDays::SelectedRole: return d == m_date;
    case CalendarDays::RecordedRole: return m_recordedSet.contains(d.toString(Qt::ISODate));
    case CalendarDays::PickableRole:
    case CalendarDays::EnabledRole: {
        const QDate last = latestDate();
        return !last.isValid() || d <= last;
    }
    case CalendarDays::NameRole: return dayName(d);
    default: return {};
    }
}

QVariantMap DateTimePickerModel::dayAt(int index) const {
    QVariantMap cell;
    const auto roles = m_days->roleNames();
    for (auto it = roles.cbegin(); it != roles.cend(); ++it)
        cell.insert(QString::fromLatin1(it.value()), dayData(index, it.key()));
    return cell;
}

QVariantList DateTimePickerModel::dayList() const {
    QVariantList out;
    for (int i = 0; i < 42; ++i)
        out.append(dayAt(i));
    return out;
}

bool DateTimePickerModel::canNextMonth() const {
    const QDate last = latestDate();
    return !last.isValid() || m_view.addMonths(1) <= last;
}

void DateTimePickerModel::reset(qint64 ms) {
    const QDateTime at = ms > 0 ? QDateTime::fromMSecsSinceEpoch(ms, zone()) : now();
    m_time = QTime(at.time().hour(), at.time().minute(), at.time().second());
    m_date = QDate();
    setDate(at.date());
    emit changed();
    emit quickPicksChanged();
}

void DateTimePickerModel::selectDay(const QString& key) {
    const QDate day = QDate::fromString(key, Qt::ISODate);
    const QDate last = latestDate();
    if (!day.isValid() || (last.isValid() && day > last))
        return;
    setDate(day);
}

void DateTimePickerModel::moveDay(int count) {
    QDate day = m_date.addDays(count);
    const QDate last = latestDate();
    if (last.isValid() && day > last)
        day = last;
    setDate(day);
}

void DateTimePickerModel::shiftMonth(int months) {
    QDate day = m_date.addMonths(months);
    const QDate last = latestDate();
    if (last.isValid() && day > last)
        day = last;
    setDate(day);
}

QVariantList DateTimePickerModel::quickPicks() const {
    const QDateTime n = now();
    return {
        QVariantMap{{"id", "hourAgo"}, {"label", tr("1 h ago")}, {"enabled", true}},
        QVariantMap{{"id", "morning"},
                    {"label", tr("This morning %1").arg(QStringLiteral("08:00"))},
                    {"enabled", n.time().hour() >= kMorningHour}},
        QVariantMap{{"id", "yesterday"}, {"label", tr("Yesterday")}, {"enabled", true}},
        QVariantMap{{"id", "now"}, {"label", tr("Now")}, {"enabled", true}},
    };
}

void DateTimePickerModel::pick(const QString& id) {
    const QDateTime n = now();
    if (id == QLatin1String("hourAgo")) {
        setValue(n.toMSecsSinceEpoch() - kHourMs);
    } else if (id == QLatin1String("morning")) {
        m_time = QTime(kMorningHour, 0, 0);
        setDate(n.date());
        emit changed();
    } else if (id == QLatin1String("yesterday")) {
        // The day before today, at the time already in the fields.
        setDate(n.date().addDays(-1));
    } else if (id == QLatin1String("now")) {
        // Now is the latest moment there is to see.
        const qint64 ms = n.toMSecsSinceEpoch();
        setValue(m_latest > 0 ? std::min(ms, m_latest) : ms);
    }
}

void DateTimePickerModel::step(Field field, int delta) {
    auto wrap = [](int v, int n) { return ((v % n) + n) % n; };
    switch (field) {
    case Field::Hour: setHour(wrap(hour() + delta, 24)); break;
    case Field::Minute: setMinute(wrap(minute() + delta, 60)); break;
    case Field::Second: setSecond(wrap(second() + delta, 60)); break;
    }
}

void DateTimePickerModel::setFieldText(Field field, const QString& text) {
    bool ok = false;
    const int v = text.trimmed().toInt(&ok);
    const int limit = field == Field::Hour ? 24 : 60;
    if (!ok || v < 0 || v >= limit) {
        emit changed();  // Puts the field's text back.
        return;
    }
    switch (field) {
    case Field::Hour: setHour(v); break;
    case Field::Minute: setMinute(v); break;
    case Field::Second: setSecond(v); break;
    }
}

QString DateTimePickerModel::valueText() const {
    return QLocale().toString(m_date, QStringLiteral("ddd d MMM yyyy")) + QStringLiteral(", ") +
           m_time.toString(QStringLiteral("HH:mm:ss")) + QLatin1Char(' ') + zoneText();
}

QString DateTimePickerModel::shortText() const {
    return QLocale().toString(m_date, QStringLiteral("d MMM")) + QLatin1Char(' ') +
           m_time.toString(QStringLiteral("HH:mm"));
}

QString DateTimePickerModel::error() const {
    if (m_latest > 0 && value() > m_latest)
        return tr("That time is still to come");
    return {};
}

bool DateTimePickerModel::apply() {
    if (!canApply())
        return false;
    emit accepted(value());
    return true;
}
