// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "DateTimePickerModel.h"

#include <QObject>
#include <QVariantList>
#include <utility>
#include <QtQml/qqmlregistration.h>

// A time range: one of the presets (last hour, today, last 7 days...) or a
// custom range whose two ends are DateTimePickerModels, so the custom part
// reuses the DateTimePicker's calendar and time fields.
class TimeRangePickerModel : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString timeZone READ timeZone WRITE setTimeZone NOTIFY changed)
    // [{id, label}]; "custom" last.
    Q_PROPERTY(QVariantList presets READ presets CONSTANT)
    Q_PROPERTY(QString preset READ preset WRITE choose NOTIFY changed)
    Q_PROPERTY(bool custom READ custom NOTIFY changed)
    Q_PROPERTY(DateTimePickerModel* from READ from CONSTANT)
    Q_PROPERTY(DateTimePickerModel* to READ to CONSTANT)
    // The range now, ms since epoch.
    Q_PROPERTY(qint64 start READ start NOTIFY changed)
    Q_PROPERTY(qint64 end READ end NOTIFY changed)
    // "Last 24 hours", or "26 Dec 08:00 to 27 Dec 09:30 CET" for a custom range.
    Q_PROPERTY(QString rangeText READ rangeText NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool canApply READ canApply NOTIFY changed)

  public:
    explicit TimeRangePickerModel(QObject* parent = nullptr);

    QString timeZone() const { return m_from->timeZone(); }
    void setTimeZone(const QString& zone);
    QVariantList presets() const;
    QString preset() const { return m_preset; }
    bool custom() const { return m_preset == QLatin1String("custom"); }
    DateTimePickerModel* from() const { return m_from; }
    DateTimePickerModel* to() const { return m_to; }
    qint64 start() const;
    qint64 end() const;
    QString rangeText() const;
    QString error() const;
    bool canApply() const { return error().isEmpty(); }

    // A preset id; choosing "custom" starts from the range shown so far.
    Q_INVOKABLE void choose(const QString& id);
    // Emits applied when the range can be used.
    Q_INVOKABLE bool apply();

    void setNowForTest(const QDateTime& now);

  signals:
    void changed();
    void applied(qint64 start, qint64 end);

  private:
    QDateTime now() const;
    // The preset's range, from now.
    std::pair<qint64, qint64> presetRange(const QString& id) const;

    DateTimePickerModel* m_from;
    DateTimePickerModel* m_to;
    QString m_preset = QStringLiteral("last24h");
    QDateTime m_nowOverride;
};
