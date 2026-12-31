// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "SiteManager.h"
#include "SecretStore.h"
#include "AppDatabase.h"
#include "CoordinatorClient.h"
#include "CoordinatorManager.h"
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRestReply>
#include <QSet>
#include <QStringList>
#include <QUrl>
#include <QUuid>
#include <algorithm>
#include <iterator>

// Matches BackendClient's own health-poll interval, for the same reason: light
// enough for a timer that runs for the app's whole lifetime, fast enough that
// picking up a Coordinator that comes up late is imperceptibly different from
// instant.
constexpr int kCoordinatorRefreshIntervalMs = 5000;

// Set once a defaults file has been imported, so deleting the imported sites
// later does not bring them back on the next start.
constexpr auto kDefaultSitesImportedKey = "default_sites_imported";

SiteManager::SiteManager(AppDatabase* db, CoordinatorManager* coordinatorManager, QObject* parent)
    : QAbstractListModel(parent), m_db(db), m_coordinatorManager(coordinatorManager) {
    connect(this, &QAbstractListModel::rowsInserted, this, &SiteManager::countChanged);
    connect(this, &SiteManager::activeSiteChanged, this, &SiteManager::activeSiteIndexChanged);
    connect(this, &QAbstractListModel::rowsRemoved, this, &SiteManager::countChanged);
    // Only a mode change rebuilds: adding or removing an endpoint of the
    // deployment keeps the same sites.
    connect(m_coordinatorManager, &CoordinatorManager::modeChanged, this,
            &SiteManager::rebuildForModeChange);
    // A session change (sign-in or sign-out) needs the same rebuild: a fresh
    // GET /me/sites, or pruning a signed-out connection's sites from the
    // dropdown/menus.
    connect(m_coordinatorManager, &CoordinatorManager::sessionsChanged, this,
            &SiteManager::rebuildForModeChange);

    if (m_coordinatorManager->isCoordinatorMode()) {
        refreshCoordinatorSites();
        wireCoordinatorSessionRetries();
    } else {
        loadLocalSites();
    }

    // Retries GET /me/sites on a timer, but only while the visible list is
    // still empty. Once a site has landed, rebuilding every client on each
    // tick would just be wasted work and flicker every status dot. No-op in
    // local mode, where refreshCoordinatorSites() early-returns.
    m_coordinatorRefreshTimer.setInterval(kCoordinatorRefreshIntervalMs);
    connect(&m_coordinatorRefreshTimer, &QTimer::timeout, this, [this] {
        if (m_sites.isEmpty())
            refreshCoordinatorSites();
    });
    m_coordinatorRefreshTimer.start();
}

void SiteManager::loadLocalSites() {
    for (const auto& sr : m_db->loadSites()) {
        SiteEntry site{sr.id, sr.name, {}};
        for (const auto& nr : m_db->loadNodes(sr.id)) {
            site.nodes.append({nr.id, nr.url});
            createClient(nr.id, nr.url, sr.id)->checkHealth();
        }
        m_sites.append(std::move(site));
    }
}

int SiteManager::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_sites.size();
}

QVariant SiteManager::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_sites.size())
        return {};
    const auto& site = m_sites.at(index.row());
    switch (role) {
    case SiteIdRole:
        return site.id;
    case SiteNameRole:
        return site.name;
    case SiteNodeCountRole:
        return site.nodes.size();
    case SiteWorstStatusRole:
        return static_cast<int>(worstStatus(site));
    case SitePrimaryUrlRole:
        return site.nodes.isEmpty() ? QString{} : site.nodes.first().url;
    case SiteVersionRole: {
        if (site.nodes.isEmpty())
            return QString{};
        const auto* client = m_clients.value(site.nodes.first().id);
        return client ? client->version() : QString{};
    }
    case SiteCoordinatorUrlRole:
        return site.coordinatorUrl;
    case SiteProRequiredRole:
        return site.proRequired;
    case SiteLiveVideoRole:
        return liveVideo(site.id);
    default:
        return {};
    }
}

QHash<int, QByteArray> SiteManager::roleNames() const {
    return {
        {SiteIdRole, "siteId"},
        {SiteNameRole, "siteName"},
        {SiteNodeCountRole, "siteNodeCount"},
        {SiteWorstStatusRole, "siteWorstStatus"},
        {SitePrimaryUrlRole, "sitePrimaryUrl"},
        {SiteVersionRole, "siteVersion"},
        {SiteCoordinatorUrlRole, "siteCoordinatorUrl"},
        {SiteProRequiredRole, "siteProRequired"},
        {SiteLiveVideoRole, "siteLiveVideo"},
    };
}

void SiteManager::setActiveSiteIndex(int i) {
    if (i == m_activeSiteIndex || i < 0 || i >= m_sites.size() || m_sites.at(i).proRequired)
        return;
    m_activeSiteIndex = i;
    emit activeSiteChanged();
}

void SiteManager::requestActiveSite(int i) {
    if (i == m_activeSiteIndex || i < 0 || i >= m_sites.size() || m_sites.at(i).proRequired) {
        emit activeSiteIndexChanged();
        return;
    }
    const QString id = m_sites.at(i).id;
    auto go = [this, id] { setActiveSiteIndex(siteIndexById(id)); };
    if (!m_switchGuard) {
        go();
        return;
    }
    m_switchGuard(tr("Save the changes to the layout before switching to %1?").arg(m_sites.at(i).name),
                  go, [this] { emit activeSiteIndexChanged(); });
}

QString SiteManager::activeSiteId() const {
    if (m_activeSiteIndex < 0 || m_activeSiteIndex >= m_sites.size())
        return {};
    return m_sites.at(m_activeSiteIndex).id;
}

int SiteManager::importDefaultSites(const QString& path) {
    if (m_coordinatorManager->isCoordinatorMode() || !m_sites.isEmpty() ||
        m_db->preference(kDefaultSitesImportedKey) == QLatin1String("1"))
        return 0;

    QFile file(path);
    if (!file.exists())
        return 0;
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "SiteManager: cannot read default sites file" << path << ":"
                   << file.errorString();
        return 0;
    }

    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        qWarning() << "SiteManager: ignoring default sites file" << path << ":"
                   << parseError.errorString();
        return 0;
    }
    const auto sites = doc.object().value("sites");
    if (!doc.isObject() || !sites.isArray()) {
        qWarning() << "SiteManager: ignoring default sites file" << path
                   << ": expected an object with a \"sites\" array";
        return 0;
    }

    // Every entry is checked before anything is added, so a bad entry leaves
    // the site list untouched.
    QList<QPair<QString, QString>> entries;
    for (const auto& value : sites.toArray()) {
        const auto obj = value.toObject();
        const QString name = obj.value("name").toString().trimmed();
        const QString url = obj.value("url").toString().trimmed();
        const QUrl parsed(url, QUrl::StrictMode);
        const bool validUrl = parsed.isValid() && !parsed.host().isEmpty() &&
                              (parsed.scheme() == "http" || parsed.scheme() == "https");
        if (!value.isObject() || name.isEmpty() || !validUrl) {
            qWarning() << "SiteManager: ignoring default sites file" << path
                       << ": each site needs a name and an http(s) url";
            return 0;
        }
        entries.append({name, url});
    }

    // Direct mode holds any number of sites, each with its own sign-in.
    for (const auto& entry : entries)
        addNode(addSite(entry.first), entry.second);
    if (!entries.isEmpty())
        setActiveSiteIndex(0);
    m_db->setPreference(kDefaultSitesImportedKey, "1");
    return int(entries.size());
}

void SiteManager::resetDefaultSitesImportForTest() {
    m_db->setPreference(kDefaultSitesImportedKey, "0");
}

QString SiteManager::siteName(const QString& siteId) const {
    const int i = siteIndexById(siteId);
    return i < 0 ? QString() : m_sites.at(i).name;
}

QString SiteManager::activeSiteName() const {
    if (m_activeSiteIndex < 0 || m_activeSiteIndex >= m_sites.size())
        return {};
    return m_sites.at(m_activeSiteIndex).name;
}

int SiteManager::activeSiteStatus() const {
    if (m_activeSiteIndex < 0 || m_activeSiteIndex >= m_sites.size())
        return static_cast<int>(BackendClient::Status::Disconnected);
    return static_cast<int>(worstStatus(m_sites.at(m_activeSiteIndex)));
}

QString SiteManager::activeSiteVersion() const {
    if (m_activeSiteIndex < 0 || m_activeSiteIndex >= m_sites.size())
        return {};
    const auto& site = m_sites.at(m_activeSiteIndex);
    if (site.nodes.isEmpty())
        return {};
    const auto* client = m_clients.value(site.nodes.first().id);
    return client ? client->version() : QString{};
}

QString SiteManager::activeSiteCoordinatorUrl() const {
    if (m_activeSiteIndex < 0 || m_activeSiteIndex >= m_sites.size())
        return {};
    return m_sites.at(m_activeSiteIndex).coordinatorUrl;
}

QString SiteManager::addSite(const QString& name) {
    if (m_coordinatorManager->isCoordinatorMode())
        return {};
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_db->insertSite(id, name, QDateTime::currentSecsSinceEpoch());
    beginInsertRows({}, m_sites.size(), m_sites.size());
    m_sites.append({id, name, {}});
    endInsertRows();
    if (m_sites.size() == 1)
        emit activeSiteChanged();
    return id;
}

void SiteManager::removeSite(const QString& siteId) {
    const int i = siteIndexById(siteId);
    if (i < 0)
        return;
    for (const auto& node : m_sites.at(i).nodes) {
        delete m_clients.take(node.id);
        // The site's sign-in goes with it.
        if (m_sites.at(i).coordinatorUrl.isEmpty()) {
            m_db->setPreference("auth." + node.id + ".username", {});
            m_db->secrets()->removePrefix("auth." + node.id + ".");
        }
    }
    m_db->deleteSite(siteId);
    beginRemoveRows({}, i, i);
    m_sites.removeAt(i);
    endRemoveRows();
    // qBound(0, x, m_sites.size() - 1) would violate its min <= max
    // precondition once the last site is removed (size() - 1 == -1); 0 is a
    // safe placeholder since an out-of-range index already means "no active
    // site" elsewhere.
    const int newIndex = m_sites.isEmpty() ? 0 : qBound(0, m_activeSiteIndex, m_sites.size() - 1);
    if (newIndex != m_activeSiteIndex || i <= m_activeSiteIndex)
        m_activeSiteIndex = newIndex;
    emit activeSiteChanged();
}

void SiteManager::addNode(const QString& siteId, const QString& address) {
    const QString url = normalisedUrl(address);
    if (m_coordinatorManager->isCoordinatorMode())
        return;
    const int i = siteIndexById(siteId);
    if (i < 0)
        return;
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_db->insertNode(id, siteId, url, QDateTime::currentSecsSinceEpoch());
    const QString pin = m_trustedUrls.take(url);
    if (!pin.isEmpty())
        m_db->setNodePin(id, pin);
    m_sites[i].nodes.append({id, url});
    createClient(id, url, siteId)->checkHealth();
    const auto idx = index(i);
    emit dataChanged(idx, idx, {SiteNodeCountRole, SiteWorstStatusRole, SitePrimaryUrlRole});
    if (i == m_activeSiteIndex)
        emit activeSiteChanged();
}

void SiteManager::removeNode(const QString& nodeId) {
    for (int i = 0; i < m_sites.size(); ++i) {
        auto& nodes = m_sites[i].nodes;
        for (int j = 0; j < nodes.size(); ++j) {
            if (nodes.at(j).id != nodeId)
                continue;
            delete m_clients.take(nodeId);
            m_db->deleteNode(nodeId);
            nodes.removeAt(j);
            const auto idx = index(i);
            emit dataChanged(idx, idx,
                             {SiteNodeCountRole, SiteWorstStatusRole, SitePrimaryUrlRole});
            if (i == m_activeSiteIndex)
                emit activeSiteChanged();
            return;
        }
    }
}

void SiteManager::checkHealth(const QString& siteId) {
    const int i = siteIndexById(siteId);
    if (i < 0)
        return;
    for (const auto& node : m_sites.at(i).nodes) {
        if (auto* client = m_clients.value(node.id))
            client->checkHealth();
    }
}

void SiteManager::testConnection(const QString& address) {
    const QString url = normalisedUrl(address);
    delete m_testClient;
    m_testUrl = url;
    if (!m_testFingerprint.isEmpty()) {
        m_testFingerprint.clear();
        emit testFingerprintChanged();
    }
    m_testClient = new BackendClient("_test", QUrl(url), this);
    m_testClient->setPinnedFingerprint(m_trustedUrls.value(url));
    connect(m_testClient, &BackendClient::statusChanged, this, [this] {
        if (m_testClient->status() == BackendClient::Status::Connecting)
            return;
        const bool ok = m_testClient->status() == BackendClient::Status::Online;
        if (!ok && m_testClient->trust() == QLatin1String("unknown")) {
            m_testFingerprint = m_testClient->serverFingerprint();
            emit testFingerprintChanged();
        }
        emit testConnectionResult(ok, m_testClient->version());
        m_testClient->deleteLater();
        m_testClient = nullptr;
    });
    m_testClient->checkHealth();
}

QString SiteManager::trustText() const { return BackendClient::unknownServerText(); }

QString SiteManager::normalisedUrl(const QString& url) {
    QString u = url.trimmed();
    if (!u.isEmpty() && !u.contains(QStringLiteral("://")))
        u.prepend(QStringLiteral("https://"));
    while (u.endsWith(QLatin1Char('/')))
        u.chop(1);
    return u;
}

void SiteManager::trustTestedServer() {
    if (m_testFingerprint.isEmpty() || m_testUrl.isEmpty())
        return;
    m_trustedUrls.insert(m_testUrl, m_testFingerprint);
    testConnection(m_testUrl);
}

BackendClient* SiteManager::clientForNode(const QString& nodeId) const {
    return m_clients.value(nodeId, nullptr);
}

BackendClient* SiteManager::clientForSite(const QString& siteId) const {
    const int i = siteIndexById(siteId);
    if (i < 0 || m_sites.at(i).nodes.isEmpty())
        return nullptr;
    return m_clients.value(m_sites.at(i).nodes.first().id, nullptr);
}

BackendClient* SiteManager::createClient(const QString& nodeId, const QString& url,
                                         const QString& siteId, const QString& coordinatorUrl) {
    auto* client = new BackendClient(nodeId, QUrl(url), this);
    m_clients.insert(nodeId, client);
    // A site added here is trusted by the certificate pinned for it; one
    // from a Coordinator by the usual certificate checks.
    client->setRequiresPin(coordinatorUrl.isEmpty());
    client->setPinnedFingerprint(m_db->nodePin(nodeId));
    client->setLiveVideo(LiveTransport::modeFromString(liveVideo(siteId)));
    connect(client, &BackendClient::pinned, this,
            [this, nodeId](const QString& fingerprint) { m_db->setNodePin(nodeId, fingerprint); });

    if (coordinatorUrl.isEmpty()) {
        // Each node manages its own user database (see BackendClient::signIn's
        // per-node setup/login), so a session is persisted and restored per
        // node, not per site.
        // The tokens are kept in the secret store; ones an earlier version
        // kept as preferences move there.
        SecretStore* secrets = m_db->secrets();
        const QString accessKey = "auth." + nodeId + ".access_token";
        const QString refreshKey = "auth." + nodeId + ".refresh_token";
        for (const QString& key : {accessKey, refreshKey}) {
            const QString old = m_db->preference(key);
            if (old.isEmpty())
                continue;
            if (secrets->value(key).isEmpty())
                secrets->setValue(key, old);
            m_db->setPreference(key, {});
        }
        const QString accessToken = secrets->value(accessKey);
        if (!accessToken.isEmpty()) {
            client->restoreSession(m_db->preference("auth." + nodeId + ".username"), accessToken,
                                   secrets->value(refreshKey));
        }
        connect(client, &BackendClient::sessionChanged, this,
                [this, nodeId, client, accessKey, refreshKey] {
                    m_db->setPreference("auth." + nodeId + ".username", client->username());
                    m_db->secrets()->setValue(accessKey, client->accessToken());
                    m_db->secrets()->setValue(refreshKey, client->refreshToken());
                });
    } else {
        // Coordinator mode: this site's session is a Coordinator-issued, site-scoped
        // token, never this BE's own local login. nodeId is the be_id
        // Coordinator knows it by.
        const QString beId = nodeId;
        client->setCoordinatorTokenProvider([this, coordinatorUrl, beId](auto done) {
            requestCoordinatorSiteToken(coordinatorUrl, beId, std::move(done));
        });
        client->requestCoordinatorToken();
    }

    connect(client, &BackendClient::statusChanged, this, [this, siteId] {
        const int i = siteIndexById(siteId);
        if (i < 0)
            return;
        const auto idx = index(i);
        emit dataChanged(idx, idx, {SiteWorstStatusRole});
        if (i == m_activeSiteIndex)
            emit activeSiteChanged();
    });

    connect(client, &BackendClient::versionChanged, this, [this, siteId] {
        const int i = siteIndexById(siteId);
        if (i < 0)
            return;
        const auto idx = index(i);
        emit dataChanged(idx, idx, {SiteVersionRole});
        if (i == m_activeSiteIndex)
            emit activeSiteChanged();
    });

    return client;
}

namespace {
QString liveVideoKey(const QString& siteId) {
    return QStringLiteral("site/%1/liveVideo").arg(siteId);
}
} // namespace

QString SiteManager::liveVideo(const QString& siteId) const {
    return LiveTransport::modeName(
        LiveTransport::modeFromString(m_db->preference(liveVideoKey(siteId))));
}

void SiteManager::setLiveVideo(const QString& siteId, const QString& mode) {
    const LiveTransport::Mode chosen = LiveTransport::modeFromString(mode);
    if (LiveTransport::modeName(chosen) == liveVideo(siteId))
        return;
    m_db->setPreference(liveVideoKey(siteId), LiveTransport::modeName(chosen));
    const int i = siteIndexById(siteId);
    if (i < 0)
        return;
    for (const NodeEntry& node : m_sites.at(i).nodes) {
        if (auto* client = m_clients.value(node.id))
            client->setLiveVideo(chosen);
    }
    const auto idx = index(i);
    emit dataChanged(idx, idx, {SiteLiveVideoRole});
}

QVariantList SiteManager::liveVideoOptions() const {
    return {
        QVariantMap{{"value", QStringLiteral("webrtc")}, {"text", tr("WebRTC")}},
        QVariantMap{{"value", QStringLiteral("webrtc-only")}, {"text", tr("WebRTC only")}},
        QVariantMap{{"value", QStringLiteral("rtsp")}, {"text", tr("RTSP/RTSPS")}},
    };
}

int SiteManager::siteIndexById(const QString& siteId) const {
    for (int i = 0; i < m_sites.size(); ++i)
        if (m_sites.at(i).id == siteId)
            return i;
    return -1;
}

QStringList SiteManager::storedDirectSiteNames() const {
    QStringList names;
    for (const auto& site : m_db->loadSites())
        names.append(site.name);
    return names;
}

void SiteManager::forgetDirectSites() {
    if (m_coordinatorManager->isCoordinatorMode())
        return;
    while (!m_sites.isEmpty())
        removeSite(m_sites.first().id);
}

bool SiteManager::siteProRequired(const QString& siteId) const {
    const int i = siteIndexById(siteId);
    return i >= 0 && m_sites.at(i).proRequired;
}

BackendClient::Status SiteManager::worstStatus(const SiteEntry& site) const {
    auto result = BackendClient::Status::Disconnected;
    for (const auto& node : site.nodes) {
        const auto* client = m_clients.value(node.id);
        if (!client)
            continue;
        switch (client->status()) {
        case BackendClient::Status::Error:
            return BackendClient::Status::Error;
        case BackendClient::Status::Online:
            result = BackendClient::Status::Online;
            break;
        case BackendClient::Status::Connecting:
            if (result != BackendClient::Status::Online)
                result = BackendClient::Status::Connecting;
            break;
        default:
            break;
        }
    }
    return result;
}

void SiteManager::clearSitesAndClients() {
    for (auto& site : m_sites)
        for (auto& node : site.nodes)
            delete m_clients.take(node.id);
    m_sites.clear();
}

void SiteManager::refreshCoordinatorSites() {
    if (!m_coordinatorManager->isCoordinatorMode())
        return;
    ++m_coordinatorRefreshAttemptCount;
    auto* client = m_coordinatorManager->client();
    if (!client)
        return;
    // One deployment, one site list. A failed request (every endpoint down)
    // keeps the list as it was: losing an endpoint never drops sites.
    const QString url = m_coordinatorManager->primaryUrl();
    client->get("/me/sites", this, [this, url](QRestReply& reply) {
        if (!reply.isSuccess())
            return;
        const auto doc = reply.readJson();
        QList<RemoteSiteDto> parsed;
        if (doc && doc->isArray()) {
            for (const auto& v : doc->array())
                parsed.append(fromJson(v.toObject(), url));
        }
        applyRemoteSites(parsed);
    });
}

void SiteManager::wireCoordinatorSessionRetries() {
    if (auto* client = m_coordinatorManager->client()) {
        connect(client, &CoordinatorClient::sessionChanged, this,
                &SiteManager::refreshCoordinatorSites, Qt::UniqueConnection);
    }
}

// aud-scoped tokens have no separate refresh of their own. This is called
// again, in full, whenever BackendClient's own expiry timer decides it's
// time to renew (see BackendClient::refreshAccessToken).
void SiteManager::requestCoordinatorSiteToken(const QString& coordinatorUrl, const QString& beId,
                                              BackendClient::SessionResultCallback done) {
    auto* client = m_coordinatorManager->clientFor(coordinatorUrl);
    if (!client) {
        done(false, {}, {}, {});
        return;
    }
    client->post("/me/sites/" + beId + "/token", {}, this, [done](QRestReply& reply) {
        if (!reply.isSuccess()) {
            done(false, {}, {}, {});
            return;
        }
        const auto doc = reply.readJson();
        if (!doc || !doc->isObject()) {
            done(false, {}, {}, {});
            return;
        }
        const auto obj = doc->object();
        const auto userObj = obj.value("user").toObject();
        done(true, obj.value("access_token").toString(), userObj.value("username").toString(),
             userObj.value("role").toString());
    });
}

void SiteManager::seedRemoteSiteForTest(const QString& coordinatorUrl, const QString& beId,
                                        const QString& name, const QString& beUrl,
                                        bool proRequired) {
    if (!m_coordinatorManager->clientFor(coordinatorUrl))
        return;
    auto sites = m_remoteSites;
    sites.append({beId, name, beUrl, m_coordinatorManager->primaryUrl(), proRequired});
    applyRemoteSites(sites);
}

void SiteManager::clearRemoteSitesForTest() {
    m_remoteSites.clear();
    // Only rebuild the visible list from it in Coordinator mode. In direct
    // mode the visible list is the direct sites.
    if (m_coordinatorManager->isCoordinatorMode())
        rebuildVisibleSitesFromRemote();
}

void SiteManager::applyRemoteSites(const QList<RemoteSiteDto>& sites) {
    // A site listed twice (one be_id) is one site.
    QList<RemoteSiteDto> unique;
    QSet<QString> seen;
    for (const auto& site : sites) {
        if (!site.beId.isEmpty() && !seen.contains(site.beId)) {
            seen.insert(site.beId);
            unique.append(site);
        }
    }
    m_remoteSites = unique;
    rebuildVisibleSitesFromRemote();
}

// Rebuilds the whole visible list from the deployment's last-known answer
// rather than patching the model. It runs only on a Coordinator response,
// never on a hot path.
void SiteManager::rebuildVisibleSitesFromRemote() {
    beginResetModel();
    clearSitesAndClients();
    for (const auto& remote : m_remoteSites) {
        SiteEntry site{remote.beId, remote.name, {{remote.beId, remote.beUrl}},
                       remote.coordinatorUrl, remote.proRequired};
        m_sites.append(std::move(site));
        // A site the Coordinator won't open is listed without a client, so
        // the app never asks for its token or reaches it.
        if (!remote.proRequired)
            createClient(remote.beId, remote.beUrl, remote.beId, remote.coordinatorUrl)
                ->checkHealth();
    }
    endResetModel();
    // The active site is the first one the Coordinator opens.
    const auto usable = std::find_if(m_sites.cbegin(), m_sites.cend(),
                                     [](const SiteEntry& s) { return !s.proRequired; });
    m_activeSiteIndex = usable == m_sites.cend() ? 0 : int(usable - m_sites.cbegin());
    emit countChanged();
    emit activeSiteChanged();
}

// Coordinator mode started or ended, or the deployment's session changed.
// Signed out, its sites stop showing as if still reachable. Without a
// Coordinator the direct sites show.
void SiteManager::rebuildForModeChange() {
    if (m_coordinatorManager->isCoordinatorMode()) {
        if (!m_coordinatorManager->hasSession())
            m_remoteSites.clear();
        rebuildVisibleSitesFromRemote();
        refreshCoordinatorSites();
        wireCoordinatorSessionRetries();
        return;
    }

    beginResetModel();
    clearSitesAndClients();
    m_remoteSites.clear();
    loadLocalSites();
    endResetModel();
    m_activeSiteIndex = 0;
    emit countChanged();
    emit activeSiteChanged();
}

RemoteSiteDto SiteManager::fromJson(const QJsonObject& obj, const QString& coordinatorUrl) {
    return {obj.value("be_id").toString(), obj.value("name").toString(),
            obj.value("be_url").toString(), coordinatorUrl,
            obj.value("pro_required").toBool()};
}
