// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QHash>
#include <QObject>
#include <QTcpServer>
#include <memory>

// Accepts plain TCP, or TLS with one of the test certificates while tls is
// set: 1 for TestTls::kCertificate, 2 for TestTls::kOtherCertificate.
class FakeTlsServer : public QTcpServer {
  public:
    using QTcpServer::QTcpServer;
    int tls = 0;

  protected:
    void incomingConnection(qintptr handle) override;
};

#include "FakeBackendStore.h"

// Minimal local HTTP server standing in for a backend with no cameras, so QML
// tests can point a site at something reachable. /health always answers 200,
// with a "version" field while version is set.
// /auth/refresh always issues a new token, the way a backend with a valid
// refresh token would. Every other route answers 200 with an empty JSON array
// while acceptsTokens is on, and 401 while it's off, except
// /restream/credentials, which answers 404 unless restreamPassword is set.
// Built with a scenario file instead, it serves FakeBackendStore's stateful
// API, which the end-to-end tests run the real app against.
class FakeBackendServer : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString url READ url NOTIFY urlChanged)
    // 0 serves plain HTTP; 1 HTTPS with TestTls::kCertificate; 2 HTTPS with
    // TestTls::kOtherCertificate, a server whose certificate changed.
    Q_PROPERTY(int tls READ tls WRITE setTls NOTIFY urlChanged)
    // The SHA-256 fingerprint of certificate 1 and 2, as the app shows them.
    Q_PROPERTY(QString fingerprint READ fingerprint CONSTANT)
    Q_PROPERTY(QString otherFingerprint READ otherFingerprint CONSTANT)
    Q_PROPERTY(bool acceptsTokens MEMBER m_acceptsTokens)
    Q_PROPERTY(QString version MEMBER m_version)
    Q_PROPERTY(QString restreamPassword MEMBER m_restreamPassword)
    // Requests to anything other than /health, so tests can tell a settled
    // client from one stuck retrying.
    Q_PROPERTY(int requestCount READ requestCount NOTIFY requestCountChanged)
  public:
    explicit FakeBackendServer(bool acceptsTokens, QObject* parent = nullptr);
    // Serves the scenario on port, or on any free port when port is 0.
    FakeBackendServer(const QString& scenarioPath, quint16 port, QObject* parent = nullptr);
    ~FakeBackendServer() override;
    QString url() const;
    int tls() const { return m_server.tls; }
    void setTls(int tls);
    static QString fingerprint();
    static QString otherFingerprint();
    int requestCount() const { return m_requestCount; }
    // Requests to one path, /health included.
    Q_INVOKABLE int requestCountFor(const QString& path) const {
        return m_requestCountByPath.value(path);
    }

    // Answers GET path with body (JSON, status 200) until cleared. A path
    // ending in "*" answers every path that starts with the rest of it.
    Q_INVOKABLE void setRouteResponse(const QString& path, const QString& body) {
        m_routeResponses.insert(path, body.toUtf8());
    }
    Q_INVOKABLE void clearRouteResponses() { m_routeResponses.clear(); }

    // Scenario servers only: see FakeBackendStore::setDeployment and setEdition.
    Q_INVOKABLE void setDeployment(const QString& deploymentId, const QString& issuer) {
        if (m_store)
            m_store->setDeployment(deploymentId, issuer);
    }
    Q_INVOKABLE void setFreshInstall(const QString& token) {
        if (m_store)
            m_store->setFreshInstall(token);
    }
    Q_INVOKABLE void setStoppedRestreams(bool stopped) {
        if (m_store)
            m_store->setStoppedRestreams(stopped);
    }
    Q_INVOKABLE void setWebRtc(const QString& mode) {
        if (m_store)
            m_store->setWebRtc(mode);
    }
    Q_INVOKABLE void setEdition(const QString& edition) {
        if (m_store)
            m_store->setEdition(edition);
    }
    Q_INVOKABLE void setCameraPrefix(const QString& prefix) {
        if (m_store)
            m_store->setCameraPrefix(prefix);
    }
    Q_INVOKABLE void setTimezone(const QString& timezone) {
        if (m_store)
            m_store->setTimezone(timezone);
    }
    Q_INVOKABLE void setSystemTimezone(const QString& timezone) {
        if (m_store)
            m_store->setSystemTimezone(timezone);
    }
    Q_INVOKABLE void setAvailableBytes(qint64 bytes) {
        if (m_store)
            m_store->setAvailableBytes(bytes);
    }

  signals:
    void requestCountChanged();
    // A scenario server got a request for path; it answers after this.
    void requestReceived(const QString& method, const QString& path);
    void urlChanged();

  private:
    void onNewConnection();
    QByteArray respond(const QByteArray& path);

    FakeTlsServer m_server;
    bool m_acceptsTokens;
    QString m_version;
    QString m_restreamPassword;
    QHash<QString, QByteArray> m_routeResponses;
    QHash<QString, int> m_requestCountByPath;
    int m_requestCount = 0;
    int m_issuedTokens = 0;
    std::unique_ptr<FakeBackendStore> m_store;
};
