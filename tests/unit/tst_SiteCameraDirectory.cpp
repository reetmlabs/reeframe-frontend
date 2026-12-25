// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "BackendClient.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "SiteCameraDirectory.h"
#include "SiteManager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

// The cameras of the sites other than the active one, each fetched and
// streamed through that site's own session. Three fake direct sites serve
// the same camera ids, so only the site tells them apart.
class TestSiteCameraDirectory : public QObject {
    Q_OBJECT

    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;
    SiteCameraDirectory* m_dir = nullptr;
    QList<FakeBackendServer*> m_servers;

    QString addSite(const QString& name, bool signIn = true) {
        auto* server = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
        server->setCameraPrefix(name);
        m_servers.append(server);
        const QString id = m_sites->addSite(name);
        m_sites->addNode(id, server->url());
        if (signIn)
            m_sites->clientForSite(id)->signIn("admin", "e2e-password");
        return id;
    }

    QStringList rows(int role) const {
        QStringList out;
        for (int r = 0; r < m_dir->rowCount(); ++r)
            out << m_dir->index(r).data(role).toString();
        return out;
    }

    QStringList requestsTo(FakeBackendServer* server) {
        QNetworkAccessManager nam;
        QNetworkReply* reply = nam.get(QNetworkRequest(QUrl(server->url() + "/__fake/requests")));
        [&]() { QTRY_VERIFY_WITH_TIMEOUT(reply->isFinished(), 5000); }();
        QStringList seen;
        for (const QJsonValue& v : QJsonDocument::fromJson(reply->readAll()).array())
            seen << v["method"].toString() + " " + v["path"].toString();
        reply->deleteLater();
        return seen;
    }

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Site Camera Tests"));
        m_db = new AppDatabase(this);
        m_db->setPreference("coordinator.deployment", {});
        for (const auto& site : m_db->loadSites())
            m_db->deleteSite(site.id);
        m_coordinators = new CoordinatorManager(m_db, this);
        m_sites = new SiteManager(m_db, m_coordinators, this);
        m_dir = new SiteCameraDirectory(m_sites, this);
    }

    void cleanup() {
        m_coordinators->removeAll();
        m_sites->forgetDirectSites();
        qDeleteAll(m_servers);
        m_servers.clear();
    }

    void otherSitesAreListedByTheirOwnSessions() {
        const QString a = addSite("Head office");
        const QString b = addSite("Depot East");
        const QString c = addSite("Warehouse", false);
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(a));
        // The active site stays in CameraModel; the others are here.
        QTRY_COMPARE_WITH_TIMEOUT(rows(SiteCameraDirectory::CameraNameRole),
                                  (QStringList{"Depot East Front Door", "Depot East Back Yard", ""}),
                                  5000);
        QCOMPARE(rows(SiteCameraDirectory::SiteIdRole), (QStringList{b, b, c}));
        QCOMPARE(m_dir->index(2).data(SiteCameraDirectory::SiteStateRole).toString(),
                 QStringLiteral("signedOut"));
        QVERIFY(!m_dir->index(2).data(SiteCameraDirectory::SiteStateTextRole).toString().isEmpty());
        QCOMPARE(m_dir->camera(b, "cam-front").value("cameraName").toString(),
                 QStringLiteral("Depot East Front Door"));
        QVERIFY(m_dir->camera(a, "cam-front").isEmpty());

        // Signing in to the third site lists its cameras.
        m_sites->clientForSite(c)->signIn("admin", "e2e-password");
        QTRY_COMPARE_WITH_TIMEOUT(m_dir->rowCount(), 4, 5000);

        // Switching the active site swaps which site is listed.
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(b));
        QTRY_VERIFY_WITH_TIMEOUT(rows(SiteCameraDirectory::SiteIdRole).contains(a), 5000);
        QVERIFY(!rows(SiteCameraDirectory::SiteIdRole).contains(b));
    }

    void aStreamIsAskedOfTheCamerasOwnSite() {
        const QString a = addSite("Head office");
        const QString b = addSite("Depot East");
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(a));
        QTRY_VERIFY_WITH_TIMEOUT(!m_dir->camera(b, "cam-front").isEmpty(), 5000);
        QSignalSpy started(m_dir, &SiteCameraDirectory::restreamStateChanged);
        m_dir->startRestream(b, "cam-front", true);
        QTRY_COMPARE_WITH_TIMEOUT(started.count(), 1, 5000);
        QCOMPARE(started.first().at(0).toString(), b);
        QVERIFY(!started.first().at(2).toString().isEmpty());
        const QString path = QStringLiteral("POST /cameras/cam-front/restream/start?quality=sub");
        QVERIFY(requestsTo(m_servers.at(1)).contains(path));
        QVERIFY(!requestsTo(m_servers.at(0)).contains(path));
    }
};

QTEST_MAIN(TestSiteCameraDirectory)
#include "tst_SiteCameraDirectory.moc"
