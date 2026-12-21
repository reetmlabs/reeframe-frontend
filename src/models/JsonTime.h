// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QDateTime>
#include <QJsonValue>

// Unix seconds from an RFC 3339 timestamp, as the backend sends them, or from
// a plain number. Missing or unparsable values read as 0.
inline qint64 epochSecondsFromJson(const QJsonValue& value) {
    if (value.isDouble())
        return value.toInteger();
    const QDateTime time = QDateTime::fromString(value.toString(), Qt::ISODateWithMs);
    return time.isValid() ? time.toSecsSinceEpoch() : 0;
}
