// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "RestreamAuth.h"
#include "BackendClient.h"
#include <QHash>
#include <QPointer>

namespace {

struct Server {
    QPointer<BackendClient> client;
    QString announced;
};

QHash<QString, Server>& clientsByServer() {
    static QHash<QString, Server> clients;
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

void RestreamAuth::bind(const QString& restreamUrl, BackendClient* client, const QString& fingerprint) {
    const QUrl url(restreamUrl);
    if (restreamUrl.isEmpty() || !client || !isRtsp(url))
        return;
    Server& server = clientsByServer()[serverKey(url)];
    server.client = client;
    if (!fingerprint.isEmpty())
        server.announced = fingerprint;
    if (!fingerprint.isEmpty() && !client->pinnedFingerprint().isEmpty()
        && fingerprint.compare(client->pinnedFingerprint(), Qt::CaseInsensitive) != 0)
        qWarning("restream certificate differs from the site's trusted one; the trusted one is required");
}

QString RestreamAuth::fingerprintFor(const QString& pinned, const QString& announced) {
    return pinned.isEmpty() ? announced : pinned;
}

RestreamAuth::Login RestreamAuth::loginFor(const QString& restreamUrl) {
    const QUrl url(restreamUrl);
    if (!isRtsp(url))
        return {};
    const Server server = clientsByServer().value(serverKey(url));
    const BackendClient* client = server.client;
    if (!client)
        return {};
    Login login;
    if (url.scheme().toLower() == QLatin1String("rtsps"))
        login.fingerprint = fingerprintFor(client->pinnedFingerprint(), server.announced);
    if (client->hasRestreamCredentials()) {
        login.username = client->restreamUsername();
        login.password = client->restreamPassword();
    }
    return login;
}

BackendClient* RestreamAuth::clientFor(const QString& restreamUrl) {
    const QUrl url(restreamUrl);
    if (!isRtsp(url))
        return nullptr;
    return clientsByServer().value(serverKey(url)).client;
}
