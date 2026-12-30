// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "CoordinatorManager.h"
#include "AppDatabase.h"
#include "CoordinatorClient.h"
#include "SecretStore.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRandomGenerator>

namespace {
const QString kDeploymentKey = QStringLiteral("coordinator.deployment");
const QString kAccessKey = QStringLiteral("coordinator.access_token");
const QString kRefreshKey = QStringLiteral("coordinator.refresh_token");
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
    connect(m_client, &CoordinatorClient::signedOutAllDevices, this,
            &CoordinatorManager::signedOutAllDevices);
    connect(m_client, &CoordinatorClient::signOutAllDevicesFailed, this,
            &CoordinatorManager::signOutAllDevicesFailed);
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
        // An earlier version kept the tokens here; they move to the secret store.
        const QString oldAccess = obj.value("access_token").toString();
        const QString oldRefresh = obj.value("refresh_token").toString();
        if (!oldAccess.isEmpty() || !oldRefresh.isEmpty()) {
            if (m_db->secrets()->value(kAccessKey).isEmpty()) {
                m_db->secrets()->setValue(kAccessKey, oldAccess);
                m_db->secrets()->setValue(kRefreshKey, oldRefresh);
            }
            m_accessToken = m_db->secrets()->value(kAccessKey);
            m_refreshToken = m_db->secrets()->value(kRefreshKey);
            save();
        }
    }
    m_accessToken = m_db->secrets()->value(kAccessKey);
    m_refreshToken = m_db->secrets()->value(kRefreshKey);
}

void CoordinatorManager::revokeThisSessionOnServer(const QString& endpoint,
                                                   const QString& refreshToken) {
    // The Coordinator has no way yet to revoke only this app's session: its
    // POST /logout signs out every device. When it offers one, send it here.
    Q_UNUSED(endpoint);
    Q_UNUSED(refreshToken);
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
    // Only this app's session goes; other devices stay signed in.
    if (!m_accessToken.isEmpty())
        revokeThisSessionOnServer(activeEndpoint(), m_refreshToken);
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
    if (!m_client)
        return;
    if (!m_accessToken.isEmpty())
        revokeThisSessionOnServer(activeEndpoint(), m_refreshToken);
    m_client->logout();
}

void CoordinatorManager::signOutAllDevices() {
    if (m_client)
        m_client->signOutAllDevices();
    else
        emit signOutAllDevicesFailed(tr("Not signed in."));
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
    // Both tokens in one write: after a refresh the old refresh token is
    // dead within seconds, so the store must never hold it next to the new
    // access token.
    m_db->secrets()->setValues({
        {kAccessKey, m_endpoints.isEmpty() ? QString() : m_accessToken},
        {kRefreshKey, m_endpoints.isEmpty() ? QString() : m_refreshToken},
    });
    if (m_endpoints.isEmpty()) {
        m_db->setPreference(kDeploymentKey, {});
        return;
    }
    const QJsonObject obj{
        {"deployment_id", m_deploymentId},
        {"issuer", m_issuer},
        {"endpoints", QJsonArray::fromStringList(m_endpoints)},
        {"username", m_username},
    };
    m_db->setPreference(kDeploymentKey, QJsonDocument(obj).toJson(QJsonDocument::Compact));
}
