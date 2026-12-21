// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ApiError.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRestReply>

ApiError ApiError::fromReply(QRestReply& reply) {
    QByteArray body;
    if (QNetworkReply* raw = reply.networkReply())
        body = raw->readAll();
    ApiError e = fromJson(reply.httpStatus(), body);
    if (e.message.isEmpty() && e.status == 0 && reply.networkReply())
        e.message = reply.networkReply()->errorString();
    return e;
}

ApiError ApiError::fromJson(int status, const QByteArray& body) {
    ApiError e;
    e.status = status;
    const QJsonObject obj = QJsonDocument::fromJson(body).object();
    e.code = obj.value(QLatin1String("code")).toString();
    // The Pro error carries "message"; other errors carry "error".
    e.message = obj.value(QLatin1String("message")).toString();
    if (e.message.isEmpty())
        e.message = obj.value(QLatin1String("error")).toString();
    e.feature = obj.value(QLatin1String("feature")).toString();
    e.permission = obj.value(QLatin1String("permission")).toString();
    e.learnMoreUrl = obj.value(QLatin1String("learn_more_url")).toString();
    return e;
}

QString ApiError::productPageUrl() { return QStringLiteral("https://reeframe.com/pro"); }

QString ApiError::text() const {
    if (isProRequired() && !message.isEmpty())
        return message;
    if (isForbidden() && !permission.isEmpty())
        return QCoreApplication::translate("ApiError", "Your role does not allow this (needs %1).")
            .arg(permission);
    if (!message.isEmpty())
        return message;
    if (status > 0)
        return QCoreApplication::translate("ApiError", "The server answered %1.").arg(status);
    return QCoreApplication::translate("ApiError", "The server could not be reached.");
}
