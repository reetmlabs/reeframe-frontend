// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "BackendClient.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "SiteManager.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QtTest>

// A site's HTTPS server is trusted by the certificate fingerprint the user
// accepted, whoever signed it. Nothing is sent to a server showing another
// certificate, or to one that isn't trusted yet.
class tst_TlsPin : public QObject {
    Q_OBJECT
    AppDatabase* m_db = nullptr;
    FakeBackendServer* m_server = nullptr;

    static bool settled(BackendClient& c) {
        return QTest::qWaitFor([&] { return c.status() != BackendClient::Status::Connecting; }, 5000);
    }

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS TLS Pin Tests"));
    }
    void init() {
        m_db = new AppDatabase(this);
        for (const auto& site : m_db->loadSites())
            m_db->deleteSite(site.id);
        m_server = new FakeBackendServer(true, this);
        m_server->setTls(1);
    }
    void cleanup() {
        delete m_server;
        delete m_db;
    }

    void theFingerprintIsUppercaseHexPairs() {
        const QString f = m_server->fingerprint();
        QCOMPARE(f.size(), 32 * 3 - 1);
        QVERIFY(QRegularExpression("^([0-9A-F]{2}:){31}[0-9A-F]{2}$").match(f).hasMatch());
        QVERIFY(f != m_server->otherFingerprint());
    }

    void anUnpinnedServerIsShownButNotTalkedTo() {
        BackendClient c("n", QUrl(m_server->url()));
        c.checkHealth();
        QVERIFY(settled(c));
        QCOMPARE(c.status(), BackendClient::Status::Error);
        QCOMPARE(c.trust(), QStringLiteral("unknown"));
        QCOMPARE(c.serverFingerprint(), m_server->fingerprint());
        QCOMPARE(m_server->requestCountFor("/health"), 0);
    }

    void trustingTheServerPinsItAndConnects() {
        BackendClient c("n", QUrl(m_server->url()));
        QSignalSpy pinned(&c, &BackendClient::pinned);
        c.checkHealth();
        QVERIFY(settled(c));
        c.trustServer();
        QCOMPARE(pinned.count(), 1);
        QCOMPARE(pinned.at(0).at(0).toString(), m_server->fingerprint());
        QTRY_COMPARE(c.status(), BackendClient::Status::Online);
        QCOMPARE(c.trust(), QStringLiteral("trusted"));
        QVERIFY(m_server->requestCountFor("/health") > 0);
    }

    void aChangedCertificateIsRefusedAndNeverPinnedOver() {
        BackendClient c("n", QUrl(m_server->url()));
        c.setPinnedFingerprint(m_server->fingerprint());
        m_server->setTls(2);
        c.checkHealth();
        QVERIFY(settled(c));
        QCOMPARE(c.status(), BackendClient::Status::Error);
        QCOMPARE(c.trust(), QStringLiteral("changed"));
        QCOMPARE(c.serverFingerprint(), m_server->otherFingerprint());
        c.trustServer();
        QCOMPARE(c.pinnedFingerprint(), m_server->fingerprint());
        QCOMPARE(m_server->requestCountFor("/health"), 0);
    }

    void plainHttpHasNoTrustState() {
        m_server->setTls(0);
        BackendClient c("n", QUrl(m_server->url()));
        c.checkHealth();
        QTRY_COMPARE(c.status(), BackendClient::Status::Online);
        QCOMPARE(c.trust(), QString());
    }

    void aTestedServerIsPinnedForTheSiteAddedAtItsAddress() {
        CoordinatorManager coordinators(m_db);
        QString node;
        {
            SiteManager sites(m_db, &coordinators);
            QSignalSpy result(&sites, &SiteManager::testConnectionResult);
            sites.testConnection(m_server->url());
            QTRY_COMPARE(result.count(), 1);
            QCOMPARE(result.at(0).at(0).toBool(), false);
            QCOMPARE(sites.testFingerprint(), m_server->fingerprint());

            sites.trustTestedServer();
            QTRY_COMPARE(result.count(), 2);
            QCOMPARE(result.at(1).at(0).toBool(), true);

            const QString site = sites.addSite("Pinned");
            sites.addNode(site, m_server->url());
            BackendClient* c = sites.clientForSite(site);
            node = c->nodeId();
            QTRY_COMPARE(c->status(), BackendClient::Status::Online);
        }
        QCOMPARE(m_db->nodePin(node), m_server->fingerprint());
        // The pin comes back with the site.
        SiteManager again(m_db, &coordinators);
        QCOMPARE(again.clientForNode(node)->pinnedFingerprint(), m_server->fingerprint());
    }

    void trustingASiteServerKeepsThePin() {
        CoordinatorManager coordinators(m_db);
        SiteManager sites(m_db, &coordinators);
        const QString site = sites.addSite("Later");
        sites.addNode(site, m_server->url());
        BackendClient* c = sites.clientForSite(site);
        QTRY_COMPARE(c->trust(), QStringLiteral("unknown"));
        c->trustServer();
        QTRY_COMPARE(c->status(), BackendClient::Status::Online);
        QCOMPARE(m_db->nodePin(c->nodeId()), m_server->fingerprint());
    }
};

QTEST_MAIN(tst_TlsPin)
#include "tst_TlsPin.moc"
