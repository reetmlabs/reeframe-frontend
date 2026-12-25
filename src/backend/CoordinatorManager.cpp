// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "CoordinatorManager.h"
#include "AppDatabase.h"
#include "CoordinatorClient.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRandomGenerator>

namespace {
const QString kDeploymentKey = QStringLiteral("coordinator.deployment");
constexpr int kStatusTimeoutMs = 8000;

QString normalized(QString url) {
    url = url.trimmed();
    while (url.endsWith('/'))
        url.chop(1);
    return url;
}
} // namespace

CoordinatorManager::CoordinatorManager(AppDatabase* db, QObject* parent)
    : QAbstractListModel(parent), m_db(db) {
    load();
    if (!m_endpoints.isEmpty()) {
        createClient();
        // Each start begins at a random endpoint, which spreads the apps of
        // a deployment over its endpoints. Failover still goes round them.
        m_client->startAt(int(QRandomGenerator::global()->bounded(qsizetype(m_endpoints.size()))));
        if (!m_accessToken.isEmpty())
            m_client->restoreSession(m_username, m_accessToken, m_refreshToken);
    }
}

void CoordinatorManager::createClient() {
    m_client = new CoordinatorClient(QUrl(m_endpoints.first()), this);
    m_client->setEndpoints(m_endpoints);
    connect(m_client, &CoordinatorClient::sessionChanged, this, [this] {
        setSession(primaryUrl(), m_client->accessToken(), m_client->refreshToken(),
                   m_client->username());
    });
    connect(m_client, &CoordinatorClient::endpointChanged, this, [this] {
        emit activeEndpointChanged();
        if (!m_endpoints.isEmpty())
            emit dataChanged(index(0), index(m_endpoints.size() - 1), {ActiveRole});
    });
}

void CoordinatorManager::load() {
    const auto doc = QJsonDocument::fromJson(m_db->preference(kDeploymentKey).toUtf8());
    if (doc.isObject()) {
        const QJsonObject obj = doc.object();
        for (const auto& v : obj.value("endpoints").toArray())
            m_endpoints.append(v.toString());
        m_deploymentId = obj.value("deployment_id").toString();
        m_issuer = obj.value("issuer").toString();
        m_username = obj.value("username").toString();
        m_accessToken = obj.value("access_token").toString();
        m_refreshToken = obj.value("refresh_token").toString();
    }
}

void CoordinatorManager::signOutOnServer(const QString& endpoint, const QString& accessToken) {
    QNetworkRequest req(QUrl(endpoint + QStringLiteral("/logout")));
    req.setRawHeader("Authorization", "Bearer " + accessToken.toUtf8());
    req.setTransferTimeout(kStatusTimeoutMs);
    QNetworkReply* reply = m_nam.post(req, QByteArray());
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
}

int CoordinatorManager::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_endpoints.size();
}

QVariant CoordinatorManager::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_endpoints.size())
        return {};
    const QString& url = m_endpoints.at(index.row());
    switch (role) {
    case UrlRole:
        return url;
    case HasSessionRole:
        return !m_accessToken.isEmpty();
    case ActiveRole:
        return url == activeEndpoint();
    default:
        return {};
    }
}

QHash<int, QByteArray> CoordinatorManager::roleNames() const {
    return {{UrlRole, "url"}, {HasSessionRole, "hasSession"}, {ActiveRole, "active"}};
}

QString CoordinatorManager::activeEndpoint() const {
    return m_client ? m_client->currentEndpoint() : QString();
}

bool CoordinatorManager::addConnection(const QString& rawUrl) {
    const QString url = normalized(rawUrl);
    if (url.isEmpty())
        return false;
    if (!m_endpoints.isEmpty())
        return m_endpoints.contains(url);
    // The client exists before endInsertRows(): QML reads clientFor(url) as
    // soon as the row appears.
    m_endpoints.append(url);
    createClient();
    m_endpoints.clear();
    beginInsertRows({}, 0, 0);
    m_endpoints.append(url);
    endInsertRows();
    save();
    emit countChanged();
    emit modeChanged();
    emit activeEndpointChanged();
    emit sessionsChanged();
    // Learn which deployment this is, so later endpoints can be compared.
    QPointer<CoordinatorManager> self(this);
    fetchStatus(url, [self, url](bool reached, const QJsonObject& status) {
        if (!self || !reached || self->m_endpoints.value(0) != url ||
            !self->m_deploymentId.isEmpty())
            return;
        self->m_deploymentId = status.value("deployment_id").toString();
        self->m_issuer = status.value("issuer").toString();
        self->save();
        emit self->deploymentChanged();
    });
    return true;
}

void CoordinatorManager::addEndpoint(const QString& rawUrl) {
    const QString url = normalized(rawUrl);
    if (url.isEmpty()) {
        emit endpointChecked(rawUrl, tr("Enter the endpoint's address."));
        return;
    }
    if (m_endpoints.isEmpty()) {
        emit endpointChecked(url, tr("Add the Coordinator first."));
        return;
    }
    if (m_endpoints.contains(url)) {
        emit endpointChecked(url, tr("%1 is already an endpoint of this Coordinator.").arg(url));
        return;
    }
    if (!m_deploymentId.isEmpty()) {
        compareDeployment(url);
        return;
    }
    // The held deployment isn't known yet: ask one of its endpoints first.
    QPointer<CoordinatorManager> self(this);
    fetchStatus(activeEndpoint(), [self, url](bool reached, const QJsonObject& status) {
        if (!self)
            return;
        const QString id = status.value("deployment_id").toString();
        if (!reached || id.isEmpty()) {
            emit self->endpointChecked(
                url, tr("Can't verify %1: %2 doesn't report which Coordinator deployment it "
                        "belongs to.")
                         .arg(url, self->activeEndpoint()));
            return;
        }
        self->m_deploymentId = id;
        self->m_issuer = status.value("issuer").toString();
        self->save();
        emit self->deploymentChanged();
        self->compareDeployment(url);
    });
}

void CoordinatorManager::compareDeployment(const QString& url) {
    QPointer<CoordinatorManager> self(this);
    fetchStatus(url, [self, url](bool reached, const QJsonObject& status) {
        if (!self)
            return;
        if (!reached) {
            emit self->endpointChecked(url, tr("Couldn't reach %1.").arg(url));
            return;
        }
        const QString id = status.value("deployment_id").toString();
        if (id.isEmpty()) {
            emit self->endpointChecked(
                url, tr("Can't verify %1: it doesn't report which Coordinator deployment it "
                        "belongs to.")
                         .arg(url));
            return;
        }
        if (id != self->m_deploymentId || status.value("issuer").toString() != self->m_issuer) {
            emit self->endpointChecked(url, tr("This server belongs to a different Coordinator."));
            return;
        }
        if (!self->m_endpoints.contains(url) && !self->m_endpoints.isEmpty())
            self->appendEndpoint(url);
        emit self->endpointChecked(url, {});
    });
}

void CoordinatorManager::appendEndpoint(const QString& url) {
    beginInsertRows({}, m_endpoints.size(), m_endpoints.size());
    m_endpoints.append(url);
    endInsertRows();
    m_client->setEndpoints(m_endpoints);
    save();
    emit countChanged();
}

void CoordinatorManager::fetchStatus(const QString& url,
                                     std::function<void(bool, const QJsonObject&)> done) {
    QNetworkRequest req(QUrl(url + "/status"));
    req.setRawHeader("Accept", "application/json");
    req.setTransferTimeout(kStatusTimeoutMs);
    QNetworkReply* reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        const bool reached = reply->error() == QNetworkReply::NoError;
        done(reached, reached ? QJsonDocument::fromJson(reply->readAll()).object() : QJsonObject());
    });
}

void CoordinatorManager::removeConnection(const QString& rawUrl) {
    const QString url = normalized(rawUrl);
    const int i = m_endpoints.indexOf(url);
    if (i < 0)
        return;
    if (m_endpoints.size() == 1) {
        removeAll();
        return;
    }
    beginRemoveRows({}, i, i);
    m_endpoints.removeAt(i);
    endRemoveRows();
    m_client->setEndpoints(m_endpoints);
    save();
    emit countChanged();
}

void CoordinatorManager::removeAll() {
    if (m_endpoints.isEmpty())
        return;
    // Revoke the session on the Coordinator first. Sent on its own: the
    // client, and anything it has in flight, is deleted below.
    if (!m_accessToken.isEmpty())
        signOutOnServer(activeEndpoint(), m_accessToken);
    beginResetModel();
    m_endpoints.clear();
    endResetModel();
    // Deleting the client also drops any request still in flight.
    delete m_client;
    m_client = nullptr;
    m_deploymentId.clear();
    m_issuer.clear();
    m_username.clear();
    m_accessToken.clear();
    m_refreshToken.clear();
    save();
    emit countChanged();
    emit modeChanged();
    emit deploymentChanged();
    emit activeEndpointChanged();
    emit sessionsChanged();
}

void CoordinatorManager::setSession(const QString& url, const QString& accessToken,
                                    const QString& refreshToken, const QString& username) {
    if (!m_endpoints.contains(normalized(url)))
        return;
    const bool hadSession = !m_accessToken.isEmpty();
    m_accessToken = accessToken;
    m_refreshToken = refreshToken;
    m_username = username;
    save();
    if (!m_endpoints.isEmpty())
        emit dataChanged(index(0), index(m_endpoints.size() - 1), {HasSessionRole});
    // Only on sign-in or sign-out, not on every silent token refresh:
    // SiteManager rebuilds every site's client on this signal.
    if (hadSession != !accessToken.isEmpty())
        emit sessionsChanged();
}

void CoordinatorManager::logout(const QString&) {
    if (m_client)
        m_client->logout();
}

bool CoordinatorManager::hasSession(const QString& url) const {
    return isCoordinatorMode() && (url.isEmpty() || m_endpoints.contains(normalized(url))) &&
           !m_accessToken.isEmpty();
}

QString CoordinatorManager::accessToken(const QString& url) const {
    return hasSession(url) ? m_accessToken : QString();
}

QString CoordinatorManager::refreshToken(const QString& url) const {
    return hasSession(url) ? m_refreshToken : QString();
}

QString CoordinatorManager::username(const QString& url) const {
    return hasSession(url) ? m_username : QString();
}

CoordinatorClient* CoordinatorManager::clientFor(const QString& url) const {
    return m_endpoints.contains(normalized(url)) ? m_client : nullptr;
}

void CoordinatorManager::setDeploymentForTest(const QString& deploymentId, const QString& issuer) {
    m_deploymentId = deploymentId;
    m_issuer = issuer;
    save();
    emit deploymentChanged();
}

void CoordinatorManager::save() const {
    if (m_endpoints.isEmpty()) {
        m_db->setPreference(kDeploymentKey, {});
        return;
    }
    const QJsonObject obj{
        {"deployment_id", m_deploymentId},
        {"issuer", m_issuer},
        {"endpoints", QJsonArray::fromStringList(m_endpoints)},
        {"username", m_username},
        {"access_token", m_accessToken},
        {"refresh_token", m_refreshToken},
    };
    m_db->setPreference(kDeploymentKey, QJsonDocument(obj).toJson(QJsonDocument::Compact));
}
