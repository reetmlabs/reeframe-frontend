// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "CoordinatorClient.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "SiteManager.h"
#include "SitesViewModel.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QRestReply>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QTest>

// The Sites area against the fake backend answering as a Community
// Coordinator with three sites, the third past the limit.
class TestSitesViewModel : public QObject {
    Q_OBJECT

    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;
    SitesViewModel* m_vm = nullptr;
    FakeBackendServer* m_server = nullptr;

    bool proRequired(const QString& siteId) const {
        const int row = m_sites->siteIndexById(siteId);
        return m_sites->data(m_sites->index(row), SiteManager::SiteProRequiredRole).toBool();
    }

    // Every path the fake server has seen.
    QStringList requests() {
        QStringList paths;
        bool done = false;
        m_coordinators->clientFor(m_server->url())
            ->get("/__fake/requests", this, [&](QRestReply& reply) {
                for (const QJsonValue& v : reply.readJson()->array())
                    paths << v["method"].toString() + " " + v["path"].toString();
                done = true;
            });
        [&]() { QTRY_VERIFY_WITH_TIMEOUT(done, 5000); }();
        return paths;
    }

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Sites Tests"));
        m_db = new AppDatabase(this);
        m_coordinators = new CoordinatorManager(m_db, this);
        for (const QString& url : m_coordinators->urls())
            m_coordinators->removeConnection(url);
        m_sites = new SiteManager(m_db, m_coordinators, this);
        m_vm = new SitesViewModel(m_sites, m_coordinators, this);
    }

    void init() {
        m_server = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
    }
    void cleanup() {
        for (const QString& url : m_coordinators->urls())
            m_coordinators->removeConnection(url);
        delete m_server;
        m_vm->closeProSite();
        m_vm->closeRegistration();
    }

    void directModeAlwaysOffersAddSite() {
        QVERIFY(!m_vm->coordinatorMode());
        QVERIFY(m_vm->canAddSite());
        const QString a = m_sites->addSite("Direct A");
        const QString b = m_sites->addSite("Direct B");
        QVERIFY(!a.isEmpty() && !b.isEmpty());
        QVERIFY(m_vm->canAddSite());
        m_sites->removeSite(a);
        m_sites->removeSite(b);
        QVERIFY(m_vm->coordinatorUrl().isEmpty());
    }

    void coordinatorSitesCarryTheirProRequiredMark() {
        m_coordinators->addConnection(m_server->url());
        QVERIFY(m_vm->coordinatorMode());
        QVERIFY(!m_vm->canAddSite()); // not signed in yet
        m_coordinators->clientFor(m_server->url())->signIn("admin", "e2e-password");
        QTRY_COMPARE_WITH_TIMEOUT(m_sites->rowCount(), 3, 5000);
        QVERIFY(m_vm->canAddSite());
        QCOMPARE(m_vm->coordinatorUrl(), m_server->url());

        QVERIFY(!proRequired("site-hq"));
        QVERIFY(!proRequired("site-depot"));
        QVERIFY(proRequired("site-warehouse"));
        QVERIFY(m_sites->siteProRequired("site-warehouse"));
        QCOMPARE(m_sites->roleNames().value(SiteManager::SiteProRequiredRole),
                 QByteArray("siteProRequired"));
        // A site the Coordinator won't open is never asked for a token or
        // given a client.
        QTRY_VERIFY_WITH_TIMEOUT(requests().contains("POST /me/sites/site-hq/token"), 5000);
        QVERIFY(!requests().contains("POST /me/sites/site-warehouse/token"));
        QVERIFY(m_sites->clientForSite("site-warehouse") == nullptr);
        QVERIFY(m_sites->clientForSite("site-hq") != nullptr);
    }

    void openingAProRequiredSiteShowsTheProExplanation() {
        m_coordinators->addConnection(m_server->url());
        m_coordinators->clientFor(m_server->url())->signIn("admin", "e2e-password");
        QTRY_COMPARE_WITH_TIMEOUT(m_sites->rowCount(), 3, 5000);
        QCOMPARE(m_sites->activeSiteId(), QStringLiteral("site-hq"));

        QSignalSpy changed(m_vm, &SitesViewModel::proSiteChanged);
        m_vm->openSite("site-warehouse");
        QVERIFY(m_vm->proSiteOpen());
        QCOMPARE(m_vm->proSiteName(), QStringLiteral("Warehouse site"));
        QVERIFY(m_vm->proSiteText().contains("Warehouse site"));
        QVERIFY(m_vm->proSiteText().contains("Nothing has been deleted"));
        QCOMPARE(m_sites->activeSiteId(), QStringLiteral("site-hq"));
        QCOMPARE(m_sites->rowCount(), 3);
        // The Pro explanation is the app's own: no server link, no Learn more.
        QVERIFY(!m_vm->canLearnMore());

        m_vm->openSite("site-depot");
        QVERIFY(!m_vm->proSiteOpen());
        QCOMPARE(m_sites->activeSiteId(), QStringLiteral("site-depot"));
        QCOMPARE(changed.count(), 2);
    }

    void aRefusedRegisterShowsTheCoordinatorsMessage() {
        m_coordinators->addConnection(m_server->url());
        m_coordinators->clientFor(m_server->url())->signIn("admin", "e2e-password");
        QTRY_COMPARE_WITH_TIMEOUT(m_sites->rowCount(), 3, 5000);

        QSignalSpy registered(m_vm, &SitesViewModel::siteRegistered);
        m_vm->beginRegistration();
        QVERIFY(m_vm->registerOpen());
        m_vm->registerSite("Yard", "https://yard.example");
        QVERIFY(m_vm->registering());
        QTRY_VERIFY_WITH_TIMEOUT(!m_vm->registering(), 5000);
        QCOMPARE(m_vm->registerNoticeText(), QStringLiteral("Community supports up to 2 sites"));
        QVERIFY(m_vm->registerNoticePro());
        // The fake Coordinator is configured with a Learn more link.
        QVERIFY(m_vm->canLearnMore());
        QCOMPARE(m_vm->learnMoreUrl(), QStringLiteral("https://pro.example.test/sites"));
        m_vm->dismissRegisterNotice();
        QVERIFY(!m_vm->canLearnMore());
        QCOMPARE(registered.count(), 0);
        QVERIFY(m_vm->registerOpen()); // the refusal shows in the dialog
        QCOMPARE(m_sites->rowCount(), 3);
        const QStringList sent = requests().filter("POST /sites");
        QCOMPARE(sent.size(), 1);

        m_vm->closeRegistration();
        QVERIFY(!m_vm->registerOpen());
        QVERIFY(m_vm->registerNoticeText().isEmpty());
        QVERIFY(!m_vm->registerNoticePro());
    }

    void aRegisteredSiteJoinsTheList() {
        // The same Coordinator with room for more sites.
        QFile f(QFINDTESTDATA("../e2e/scenario.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        QJsonObject coordinator = root["coordinator"].toObject();
        coordinator["community_site_limit"] = 5;
        root["coordinator"] = coordinator;
        QTemporaryDir dir;
        QFile out(dir.filePath("roomy.json"));
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(QJsonDocument(root).toJson());
        out.close();
        delete m_server;
        m_server = new FakeBackendServer(out.fileName(), 0, this);

        m_coordinators->addConnection(m_server->url());
        m_coordinators->clientFor(m_server->url())->signIn("admin", "e2e-password");
        QTRY_COMPARE_WITH_TIMEOUT(m_sites->rowCount(), 3, 5000);
        QVERIFY(!m_sites->siteProRequired("site-warehouse"));

        QSignalSpy registered(m_vm, &SitesViewModel::siteRegistered);
        m_vm->beginRegistration();
        m_vm->registerSite("  Yard ", "https://yard.example");
        QTRY_COMPARE_WITH_TIMEOUT(registered.count(), 1, 5000);
        QVERIFY(!m_vm->registerOpen());
        QCOMPARE(registered.first().first().toString(), QStringLiteral("Yard"));
        QVERIFY(m_vm->registerNoticeText().isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(m_sites->rowCount(), 4, 5000);
    }

    void anEmptyFieldIsRefusedBeforeAnyRequest() {
        m_coordinators->addConnection(m_server->url());
        m_coordinators->clientFor(m_server->url())->signIn("admin", "e2e-password");
        QTRY_COMPARE_WITH_TIMEOUT(m_sites->rowCount(), 3, 5000);

        m_vm->registerSite("Yard", "  ");
        QVERIFY(!m_vm->registering());
        QVERIFY(!m_vm->registerNoticeText().isEmpty());
        QVERIFY(!m_vm->registerNoticePro());
        QVERIFY(requests().filter("POST /sites").isEmpty());
    }
};

QTEST_MAIN(TestSitesViewModel)
#include "tst_SitesViewModel.moc"
