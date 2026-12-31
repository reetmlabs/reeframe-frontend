// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QtQml/qqmlregistration.h>
#include "ApiTypes.h"
#include "BackendClient.h"
#include <QAbstractListModel>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QTimer>

#include <functional>

class AppDatabase;
class CoordinatorManager;
class CoordinatorClient;

struct NodeEntry {
    QString id;
    QString url;
};

struct SiteEntry {
    QString id;
    QString name;
    QList<NodeEntry> nodes;
    // Empty for a locally-configured site. Non-empty names the
    // Coordinator connection URL this site's GET /me/sites answer came
    // from, once at least one Coordinator connection is configured.
    QString coordinatorUrl;
    // Marked pro_required by the Coordinator: listed, but never opened and
    // without a client.
    bool proRequired = false;
};

class SiteManager : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(
        int activeSiteIndex READ activeSiteIndex WRITE setActiveSiteIndex NOTIFY activeSiteIndexChanged)
    Q_PROPERTY(QString activeSiteId READ activeSiteId NOTIFY activeSiteChanged)
    Q_PROPERTY(QString testFingerprint READ testFingerprint NOTIFY testFingerprintChanged)
    Q_PROPERTY(QString trustText READ trustText CONSTANT)
    // The choices of a site's "Live video" setting: [{value, text}].
    Q_PROPERTY(QVariantList liveVideoOptions READ liveVideoOptions CONSTANT)
    Q_PROPERTY(QString activeSiteName READ activeSiteName NOTIFY activeSiteChanged)
    Q_PROPERTY(int activeSiteStatus READ activeSiteStatus NOTIFY activeSiteChanged)
    Q_PROPERTY(QString activeSiteVersion READ activeSiteVersion NOTIFY activeSiteChanged)
    Q_PROPERTY(
        QString activeSiteCoordinatorUrl READ activeSiteCoordinatorUrl NOTIFY activeSiteChanged)

  public:

    // QML's SiteManager singleton is the instance main() created.

    static SiteManager* create(QQmlEngine*, QJSEngine*) { return QmlInstance<SiteManager>::get(); }

    enum Role {
        SiteIdRole = Qt::UserRole + 1,
        SiteNameRole,
        SiteNodeCountRole,
        SiteWorstStatusRole, // int cast of BackendClient::Status
        SitePrimaryUrlRole,
        SiteVersionRole,
        SiteCoordinatorUrlRole,
        SiteProRequiredRole,
        SiteLiveVideoRole, // "webrtc", "webrtc-only" or "rtsp"
    };
    Q_ENUM(Role)

    explicit SiteManager(AppDatabase* db, CoordinatorManager* coordinatorManager,
                         QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int activeSiteIndex() const { return m_activeSiteIndex; }
    void setActiveSiteIndex(int i);
    // What the user picks: asks first through the guard, while the layout
    // has unsaved changes. Cancel leaves the active site, and pickers
    // showing it, as they were.
    Q_INVOKABLE void requestActiveSite(int i);
    using SwitchGuard = std::function<void(const QString& question, std::function<void()> go,
                                           std::function<void()> cancelled)>;
    void setSwitchGuard(SwitchGuard guard) { m_switchGuard = std::move(guard); }
    QString activeSiteId() const;
    QString activeSiteName() const;
    int activeSiteStatus() const;
    QString activeSiteVersion() const;
    QString activeSiteCoordinatorUrl() const; // empty for a local site

    // Local mode only. In Coordinator mode sites come from GET /me/sites, so
    // addSite returns an empty ID and addNode does nothing.
    Q_INVOKABLE QString addSite(const QString& name); // returns new site ID
    Q_INVOKABLE void removeSite(const QString& siteId);
    Q_INVOKABLE void addNode(const QString& siteId, const QString& url);
    Q_INVOKABLE void removeNode(const QString& nodeId);

    // A site's "Live video" setting, kept between runs: WebRTC with the
    // restream as fallback (the default), WebRTC only, or the restream only.
    Q_INVOKABLE QString liveVideo(const QString& siteId) const;
    Q_INVOKABLE void setLiveVideo(const QString& siteId, const QString& mode);
    QVariantList liveVideoOptions() const;
    Q_INVOKABLE void checkHealth(const QString& siteId);
    Q_INVOKABLE void testConnection(const QString& url);
    // An HTTPS server the test reached but doesn't trust yet: the user
    // compares testFingerprint with the one the server printed, then
    // trustTestedServer() pins it for the node addNode() adds at that URL,
    // and tests again.
    Q_INVOKABLE void trustTestedServer();
    QString testFingerprint() const { return m_testFingerprint; }
    QString trustText() const;
    // url as a server address: https:// when it names no scheme, and no
    // trailing slash.
    static QString normalisedUrl(const QString& url);
    Q_INVOKABLE int siteIndexById(const QString& siteId) const;
    Q_INVOKABLE QString siteName(const QString& siteId) const;
    // Names of the direct sites stored on this computer.
    QStringList storedDirectSiteNames() const;
    // Removes every direct site and its sign-in from this computer. Nothing
    // changes on the sites' servers.
    void forgetDirectSites();
    // What the Coordinator said about the site, false for a direct site.
    Q_INVOKABLE bool siteProRequired(const QString& siteId) const;

    // Adds the sites listed in a defaults file such as
    // /etc/reeframe/frontend-defaults.json, without credentials. Runs only in
    // direct mode, only while no site exists, and only until one import has
    // succeeded. A missing file is
    // skipped quietly, an invalid one is logged and ignored. Returns how many
    // sites were added.
    Q_INVOKABLE int importDefaultSites(const QString& path);

    // Test-only: forgets that a defaults file was imported, so
    // importDefaultSites() runs again.
    Q_INVOKABLE void resetDefaultSitesImportForTest();

    Q_INVOKABLE BackendClient* clientForNode(const QString& nodeId) const;
    Q_INVOKABLE BackendClient* clientForSite(const QString& siteId) const;

    // Re-fetches GET /me/sites from the Coordinator deployment, at whichever
    // endpoint answers, and rebuilds the list (no-op in direct mode). Runs on
    // a mode or session change; callable directly too.
    Q_INVOKABLE void refreshCoordinatorSites();

    // Test-only: injects one remote site as if GET /me/sites had just
    // returned it, bypassing the network round trip. coordinatorUrl must
    // already be a connection CoordinatorManager knows about.
    Q_INVOKABLE void seedRemoteSiteForTest(const QString& coordinatorUrl, const QString& beId,
                                           const QString& name, const QString& beUrl,
                                           bool proRequired = false);

    // Test-only: clears every seeded/fetched remote site and rebuilds the
    // (now empty) Coordinator site list. No effect in local mode.
    Q_INVOKABLE void clearRemoteSitesForTest();

    // Test-only: how many times refreshCoordinatorSites() has actually run,
    // including failed attempts. It's the only way to observe
    // wireCoordinatorSessionRetries() retrying.
    Q_INVOKABLE int coordinatorRefreshAttemptCountForTest() const {
        return m_coordinatorRefreshAttemptCount;
    }

  signals:
    // activeSiteChanged, and a cancelled switch, so pickers show the site.
    void activeSiteIndexChanged();
    void countChanged();
    void activeSiteChanged();
    void testConnectionResult(bool success, const QString& version);
    void testFingerprintChanged();

  private:
    // coordinatorUrl empty (default) means a local site, with its session
    // restored from/persisted to AppDatabase. Non-empty
    // means this site's session comes from that Coordinator connection's
    // token endpoint instead (see requestCoordinatorSiteToken()).
    BackendClient* createClient(const QString& nodeId, const QString& url, const QString& siteId,
                                const QString& coordinatorUrl = {});
    void requestCoordinatorSiteToken(const QString& coordinatorUrl, const QString& beId,
                                     BackendClient::SessionResultCallback done);
    BackendClient::Status worstStatus(const SiteEntry& site) const;
    static RemoteSiteDto fromJson(const QJsonObject& obj, const QString& coordinatorUrl);

    void loadLocalSites();
    void clearSitesAndClients();
    void applyRemoteSites(const QList<RemoteSiteDto>& sites);
    void rebuildVisibleSitesFromRemote();
    void rebuildForModeChange();
    // Connects each Coordinator connection's sessionChanged (including a
    // silent background token refresh, unlike CoordinatorManager::sessionsChanged)
    // to retry refreshCoordinatorSites(). Qt::UniqueConnection guards repeat
    // calls against double-wiring an already-connected client.
    void wireCoordinatorSessionRetries();

    AppDatabase* m_db;
    CoordinatorManager* m_coordinatorManager;
    QList<SiteEntry> m_sites;
    QHash<QString, BackendClient*> m_clients; // nodeId → client (owned)
    QList<RemoteSiteDto> m_remoteSites; // the deployment's last GET /me/sites answer
    BackendClient* m_testClient = nullptr;
    QString m_testUrl;
    QString m_testFingerprint;
    // Fingerprints accepted for a URL, until its node is added.
    QHash<QString, QString> m_trustedUrls;
    int m_activeSiteIndex = 0;
    SwitchGuard m_switchGuard;
    // Retries GET /me/sites on a timer, but only while the visible site list
    // is still empty (see the constructor for why). Otherwise a Coordinator
    // that isn't reachable yet at FE startup leaves the site list empty
    // forever, since refreshCoordinatorSites() itself never retries a failed
    // request on its own.
    QTimer m_coordinatorRefreshTimer;
    int m_coordinatorRefreshAttemptCount = 0;
};
