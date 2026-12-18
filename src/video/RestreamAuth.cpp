// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "RestreamAuth.h"
#include "BackendClient.h"
#include <QHash>
#include <QPointer>

namespace {

QHash<QString, QPointer<BackendClient>>& clientsByServer() {
    static QHash<QString, QPointer<BackendClient>> clients;
    return clients;
}

QString serverKey(const QUrl& url) {
    return url.scheme().toLower() + "://" + url.host().toLower() + ":"
           + QString::number(url.port(554));
}

bool isRtsp(const QUrl& url) {
    const QString scheme = url.scheme().toLower();
    return scheme == QLatin1String("rtsp") || scheme == QLatin1String("rtsps");
}

} // namespace

void RestreamAuth::bind(const QString& restreamUrl, BackendClient* client) {
    const QUrl url(restreamUrl);
    if (restreamUrl.isEmpty() || !client || !isRtsp(url))
        return;
    clientsByServer().insert(serverKey(url), client);
}

QUrl RestreamAuth::authenticated(const QString& restreamUrl) {
    QUrl url(restreamUrl);
    if (!isRtsp(url) || !url.userInfo().isEmpty())
        return url;
    const BackendClient* client = clientsByServer().value(serverKey(url));
    if (!client || !client->hasRestreamCredentials())
        return url;
    url.setUserName(client->restreamUsername());
    url.setPassword(client->restreamPassword());
    return url;
}
