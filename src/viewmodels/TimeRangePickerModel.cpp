// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "TimeRangePickerModel.h"

#include <QLocale>
#include <QVariantMap>

namespace {
constexpr qint64 kHourMs = 3600 * 1000;
constexpr qint64 kDayMs = 24 * kHourMs;
}  // namespace

TimeRangePickerModel::TimeRangePickerModel(QObject* parent)
    : QObject(parent), m_from(new DateTimePickerModel(this)), m_to(new DateTimePickerModel(this)) {
    connect(m_from, &DateTimePickerModel::changed, this, &TimeRangePickerModel::changed);
    connect(m_to, &DateTimePickerModel::changed, this, &TimeRangePickerModel::changed);
}

void TimeRangePickerModel::setTimeZone(const QString& zone) {
    m_from->setTimeZone(zone);
    m_to->setTimeZone(zone);
}

QVariantList TimeRangePickerModel::presets() const {
    auto row = [](const char* id, const QString& label) {
        return QVariantMap{{"id", QString::fromLatin1(id)}, {"label", label}};
    };
    return {row("last1h", tr("Last hour")),      row("last24h", tr("Last 24 hours")),
            row("today", tr("Today")),           row("yesterday", tr("Yesterday")),
            row("last7d", tr("Last 7 days")),    row("last30d", tr("Last 30 days")),
            row("custom", tr("Custom range"))};
}

QDateTime TimeRangePickerModel::now() const {
    return (m_nowOverride.isValid() ? m_nowOverride : QDateTime::currentDateTimeUtc())
        .toTimeZone(m_from->zone());
}

void TimeRangePickerModel::setNowForTest(const QDateTime& now) {
    m_nowOverride = now;
    m_from->setNowForTest(now);
    m_to->setNowForTest(now);
    m_from->setLatest(now.toMSecsSinceEpoch());
    m_to->setLatest(now.toMSecsSinceEpoch());
    emit changed();
}

std::pair<qint64, qint64> TimeRangePickerModel::presetRange(const QString& id) const {
    const QDateTime n = now();
    const qint64 ms = n.toMSecsSinceEpoch();
    const qint64 midnight = QDateTime(n.date(), QTime(0, 0), m_from->zone()).toMSecsSinceEpoch();
    if (id == QLatin1String("last1h"))
        return {ms - kHourMs, ms};
    if (id == QLatin1String("today"))
        return {midnight, ms};
    if (id == QLatin1String("yesterday"))
        return {QDateTime(n.date().addDays(-1), QTime(0, 0), m_from->zone()).toMSecsSinceEpoch(),
                midnight};
    if (id == QLatin1String("last7d"))
        return {ms - 7 * kDayMs, ms};
    if (id == QLatin1String("last30d"))
        return {ms - 30 * kDayMs, ms};
    return {ms - kDayMs, ms};
}

void TimeRangePickerModel::choose(const QString& id) {
    if (id == m_preset)
        return;
    if (id == QLatin1String("custom")) {
        // The custom range starts from what was shown.
        const auto [s, e] = presetRange(m_preset);
        m_from->setLatest(now().toMSecsSinceEpoch());
        m_to->setLatest(now().toMSecsSinceEpoch());
        m_from->setValue(s);
        m_to->setValue(e);
    }
    m_preset = id;
    emit changed();
}

qint64 TimeRangePickerModel::start() const {
    return custom() ? m_from->value() : presetRange(m_preset).first;
}

qint64 TimeRangePickerModel::end() const {
    return custom() ? m_to->value() : presetRange(m_preset).second;
}

QString TimeRangePickerModel::rangeText() const {
    if (!custom()) {
        for (const QVariant& v : presets())
            if (v.toMap().value("id").toString() == m_preset)
                return v.toMap().value("label").toString();
    }
    const QLocale locale;
    const QString format = QStringLiteral("d MMM HH:mm");
    const QDateTime s = QDateTime::fromMSecsSinceEpoch(start(), m_from->zone());
    const QDateTime e = QDateTime::fromMSecsSinceEpoch(end(), m_from->zone());
    return tr("%1 to %2 %3").arg(locale.toString(s, format), locale.toString(e, format),
                                 m_to->zoneText());
}

QString TimeRangePickerModel::error() const {
    if (!custom())
        return {};
    if (m_to->value() <= m_from->value())
        return tr("The end must come after the start");
    if (!m_from->error().isEmpty())
        return m_from->error();
    return m_to->error();
}

bool TimeRangePickerModel::apply() {
    if (!canApply())
        return false;
    emit applied(start(), end());
    return true;
}
