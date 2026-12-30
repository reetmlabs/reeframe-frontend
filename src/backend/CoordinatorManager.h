// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QtQml/qqmlregistration.h>
#include <QAbstractListModel>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <functional>
#include <QList>
#include <QString>
#include <QStringList>

class AppDatabase;
class CoordinatorClient;

// The one Coordinator deployment this app signs in to: one identity, one
// session and one site list. It may be reached at several endpoints of that
// deployment (HA nodes, or a Primary with its Replicas); requests go to the
// active endpoint and fail over to the next when it can't be reached. The
// rows are those endpoints, shown as connection details, never as separate
// accounts. No endpoint means no Coordinator (direct mode or none yet).
class CoordinatorManager : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool isCoordinatorMode READ isCoordinatorMode NOTIFY modeChanged)
    // Signed out of the deployment while it is configured, for UI that
    // offers "sign in" whether or not a site is active.
    Q_PROPERTY(bool hasUnsignedConnection READ hasUnsignedConnection NOTIFY sessionsChanged)
    Q_PROPERTY(QString activeEndpoint READ activeEndpoint NOTIFY activeEndpointChanged)
    Q_PROPERTY(QString deploymentId READ deploymentId NOTIFY deploymentChanged)
    Q_PROPERTY(QString issuer READ issuer NOTIFY deploymentChanged)

  public:
    // QML's CoordinatorManager singleton is the instance main() created.
    static CoordinatorManager* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<CoordinatorManager>::get();
    }

    enum Role {
        UrlRole = Qt::UserRole + 1,
        HasSessionRole,
        ActiveRole, // the endpoint requests go to now
    };
    Q_ENUM(Role)

    explicit CoordinatorManager(AppDatabase* db, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool isCoordinatorMode() const { return !m_endpoints.isEmpty(); }
    bool hasUnsignedConnection() const {
        return isCoordinatorMode() && m_accessToken.isEmpty();
    }
    QString activeEndpoint() const;
    QString deploymentId() const { return m_deploymentId; }
    QString issuer() const { return m_issuer; }

    // Starts Coordinator mode with its first endpoint. Refused (false) when
    // a deployment is already held: a second, different Coordinator is not
    // offered, and another endpoint goes through addEndpoint().
    Q_INVOKABLE bool addConnection(const QString& url);
    // Adds an endpoint of the held deployment. Only after GET /status on it
    // names the same deployment_id and issuer as the held deployment;
    // otherwise endpointRefused says why. Answers endpointChecked either way.
    Q_INVOKABLE void addEndpoint(const QString& url);
    // Removes one endpoint. Removing the last one ends Coordinator mode and
    // forgets its session.
    Q_INVOKABLE void removeConnection(const QString& url);
    // Forgets the deployment: every endpoint and the session.
    Q_INVOKABLE void removeAll();

    // The deployment's session; url only has to be one of its endpoints.
    Q_INVOKABLE void setSession(const QString& url, const QString& accessToken,
                                const QString& refreshToken, const QString& username = {});
    // Signs this app out of the deployment: its tokens are forgotten, and
    // other devices stay signed in. Never just this mirror.
    Q_INVOKABLE void logout(const QString& url = {});
    // Signs the user out on every device (the Coordinator's POST /logout).
    // Answers signedOutAllDevices or signOutAllDevicesFailed.
    Q_INVOKABLE void signOutAllDevices();
    Q_INVOKABLE bool hasSession(const QString& url = {}) const;
    Q_INVOKABLE QString accessToken(const QString& url = {}) const;
    Q_INVOKABLE QString refreshToken(const QString& url = {}) const;
    Q_INVOKABLE QString username(const QString& url = {}) const;

    // The deployment's one client, for any of its endpoints; nullptr for a
    // url that isn't one of them. Its in-memory session is authoritative.
    Q_INVOKABLE CoordinatorClient* clientFor(const QString& url) const;
    CoordinatorClient* client() const { return m_client; }
    // The first endpoint, which names the deployment in the UI.
    QString primaryUrl() const { return m_endpoints.value(0); }
    Q_INVOKABLE QStringList urls() const { return m_endpoints; }

    // Test-only: records the deployment GET /status named, as if checked.
    Q_INVOKABLE void setDeploymentForTest(const QString& deploymentId, const QString& issuer);

  signals:
    void countChanged();
    // Coordinator mode started or ended.
    void modeChanged();
    // Sign-in or sign-out (not a silent token refresh).
    void sessionsChanged();
    void activeEndpointChanged();
    void deploymentChanged();
    void signedOutAllDevices();
    void signOutAllDevicesFailed(const QString& message);
    // The answer to addEndpoint(url): message is empty when it was added.
    void endpointChecked(const QString& url, const QString& message);

  private:
    void load();
    void save() const;
    void createClient();
    void appendEndpoint(const QString& url);
    // GET /status at url, unauthenticated. done(reached, body).
    void fetchStatus(const QString& url, std::function<void(bool, const QJsonObject&)> done);
    void compareDeployment(const QString& url);
    // Hook for revoking only this app's session on the Coordinator when this
    // app signs out or forgets the deployment. Empty until the Coordinator
    // offers a per-session sign-out.
    void revokeThisSessionOnServer(const QString& endpoint, const QString& refreshToken);

    AppDatabase* m_db;
    QStringList m_endpoints;
    QString m_deploymentId;
    QString m_issuer;
    QString m_username;
    QString m_accessToken;
    QString m_refreshToken;
    CoordinatorClient* m_client = nullptr;
    QNetworkAccessManager m_nam;
};
