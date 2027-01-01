// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveCtl.h"
#include <QJsonDocument>
#include <QJsonObject>

namespace LiveCtl {

namespace {

constexpr int kVersion = 1;
// The backend's limit for one message.
constexpr qsizetype kMaxMessage = 16 * 1024;

QByteArray encode(int id, const QString& type, QJsonObject fields) {
    fields.insert(QStringLiteral("id"), id);
    fields.insert(QStringLiteral("type"), type);
    fields.insert(QStringLiteral("v"), kVersion);
    return QJsonDocument(fields).toJson(QJsonDocument::Compact);
}

} // namespace

QByteArray liveStart(int id, const QString& camera, const QString& mid, const QString& quality) {
    return encode(id, QStringLiteral("live.start"),
                  {{QStringLiteral("camera"), camera},
                   {QStringLiteral("mid"), mid},
                   {QStringLiteral("quality"), quality}});
}

QByteArray liveStop(int id, const QString& mid) {
    return encode(id, QStringLiteral("live.stop"), {{QStringLiteral("mid"), mid}});
}

QByteArray qualitySet(int id, const QString& mid, const QString& quality) {
    return encode(id, QStringLiteral("quality.set"),
                  {{QStringLiteral("mid"), mid}, {QStringLiteral("quality"), quality}});
}

QByteArray ping(int id) {
    return encode(id, QStringLiteral("ping"), {});
}

Reply read(const QByteArray& data) {
    Reply r;
    if (data.size() > kMaxMessage)
        return r;
    const QJsonObject o = QJsonDocument::fromJson(data).object();
    if (o.value(QStringLiteral("v")).toInt() != kVersion)
        return r;
    r.type = o.value(QStringLiteral("type")).toString();
    const QJsonValue id = o.value(QStringLiteral("id"));
    if (id.isDouble())
        r.id = id.toInteger();
    else if (id.isString())
        r.id = id.toString();
    r.mid = o.value(QStringLiteral("mid")).toString();
    r.actual = o.value(QStringLiteral("actual")).toString();
    r.reason = o.value(QStringLiteral("reason")).toString();
    r.code = o.value(QStringLiteral("code")).toString();
    r.message = o.value(QStringLiteral("message")).toString();
    return r;
}

} // namespace LiveCtl
