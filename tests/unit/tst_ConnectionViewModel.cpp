// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "ConnectionViewModel.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "SiteManager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTest>

// The connection mode rules: never mixed, switching asks first and says
// what goes, and the notice for installs an older version left mixed.
class TestConnectionViewModel : public QObject {
    Q_OBJECT

    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;
    ConnectionViewModel* m_vm = nullptr;

    void resetPreferences() {
        for (const char* key : {"coordinator.deployment", "coordinator.connections",
                                "coordinator.set_aside", "connection.migration_dismissed"})
            m_db->setPreference(key, {});
    }

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Connection Tests"));
        m_db = new AppDatabase(this);
        resetPreferences();
        for (const auto& site : m_db->loadSites())
            m_db->deleteSite(site.id);
        m_coordinators = new CoordinatorManager(m_db, this);
        m_sites = new SiteManager(m_db, m_coordinators, this);
        m_vm = new ConnectionViewModel(m_db, m_sites, m_coordinators, this);
    }
    void cleanup() {
        m_vm->cancelSwitch();
        m_vm->clearPendingAdd();
        m_vm->closeEndpointDialog();
        m_coordinators->removeAll();
        m_sites->forgetDirectSites();
    }

    void withNoSitesBothWaysAreOpen() {
        QCOMPARE(m_vm->mode(), QStringLiteral("none"));
        m_vm->requestAddSite();
        QCOMPARE(m_vm->pendingAdd(), QStringLiteral("site"));
        m_vm->requestAddCoordinator();
        QCOMPARE(m_vm->pendingAdd(), QStringLiteral("coordinator"));
        QVERIFY(!m_vm->confirmOpen());
    }

    void aCoordinatorWhileDirectSitesExistAsksToRemoveThem() {
        const QString a = m_sites->addSite("Depot East");
        m_sites->addNode(a, "http://127.0.0.1:1");
        m_sites->addSite("Head office");
        QCOMPARE(m_vm->mode(), QStringLiteral("direct"));

        QVERIFY(!m_vm->addCoordinator("https://work.example"));
        QVERIFY(!m_coordinators->isCoordinatorMode());
        QVERIFY(m_vm->confirmOpen());
        QCOMPARE(m_vm->confirmTitle(), QStringLiteral("Use a Coordinator instead?"));
        QVERIFY(m_vm->confirmText().contains("direct sites and their sign-ins"));
        QVERIFY(m_vm->confirmText().contains("Depot East"));
        QVERIFY(m_vm->confirmText().contains("Head office"));
        QVERIFY(m_vm->confirmText().contains("Nothing is deleted on any server"));

        m_vm->cancelSwitch();
        QCOMPARE(m_sites->rowCount(), 2);
        m_vm->requestAddCoordinator();
        QVERIFY(m_vm->confirmOpen());
        m_vm->confirmSwitch();
        QVERIFY(!m_vm->confirmOpen());
        QCOMPARE(m_sites->rowCount(), 0);
        QVERIFY(m_sites->storedDirectSiteNames().isEmpty());
        QVERIFY(m_db->preference("auth." + a + ".access_token").isEmpty());
        QCOMPARE(m_vm->mode(), QStringLiteral("none"));
        QCOMPARE(m_vm->pendingAdd(), QStringLiteral("coordinator"));

        QVERIFY(m_vm->addCoordinator("https://work.example"));
        QCOMPARE(m_vm->mode(), QStringLiteral("coordinator"));
        QVERIFY(m_vm->pendingAdd().isEmpty());
        // A direct site can't be added now, and a second Coordinator isn't
        // offered: Add Coordinator adds an endpoint of this one.
        QVERIFY(m_sites->addSite("Sneaky").isEmpty());
        QVERIFY(!m_vm->addCoordinator("https://home.example"));
        m_vm->requestAddCoordinator();
        QVERIFY(m_vm->endpointDialogOpen());
    }

    void switchingToDirectSignsOutOfTheCoordinator() {
        QVERIFY(m_vm->addCoordinator("https://work.example"));
        m_coordinators->setSession("https://work.example", "tok", "ref", "ana");
        m_vm->requestSwitchToDirect();
        QCOMPARE(m_vm->confirmTitle(), QStringLiteral("Switch to direct sites?"));
        QVERIFY(m_vm->confirmText().contains("Coordinator work.example"));
        m_vm->confirmSwitch();
        QVERIFY(!m_coordinators->isCoordinatorMode());
        QVERIFY(!m_coordinators->hasSession());
        QCOMPARE(m_vm->mode(), QStringLiteral("none"));
        QCOMPARE(m_vm->pendingAdd(), QStringLiteral("site"));
    }

    void changingTheCoordinatorRemovesTheOldOne() {
        QVERIFY(m_vm->addCoordinator("https://work.example"));
        m_vm->requestChangeCoordinator();
        QCOMPARE(m_vm->confirmTitle(), QStringLiteral("Change Coordinator?"));
        m_vm->confirmSwitch();
        QVERIFY(!m_coordinators->isCoordinatorMode());
        QCOMPARE(m_vm->pendingAdd(), QStringLiteral("coordinator"));
        QVERIFY(m_vm->addCoordinator("https://home.example"));
        QCOMPARE(m_coordinators->urls(), QStringList{"https://home.example"});
    }

    void anInstallLeftMixedKeepsTheCoordinatorAndSaysWhatWasSetAside() {
        // What an older version could leave: a direct site, and two
        // Coordinators next to each other.
        m_sites->addSite("Old direct");
        resetPreferences();
        const QJsonArray legacy{QJsonObject{{"coordinator_url", "https://work.example"}},
                                QJsonObject{{"coordinator_url", "https://home.example"}}};
        m_db->setPreference("coordinator.connections",
                            QJsonDocument(legacy).toJson(QJsonDocument::Compact));
        CoordinatorManager coordinators(m_db);
        SiteManager sites(m_db, &coordinators);
        ConnectionViewModel vm(m_db, &sites, &coordinators);
        QCOMPARE(vm.mode(), QStringLiteral("coordinator"));
        QCOMPARE(sites.rowCount(), 0);
        QVERIFY(vm.migrationText().contains("kept Coordinator work.example"));
        QVERIFY(vm.migrationText().contains("Old direct"));
        QVERIFY(vm.migrationText().contains("https://home.example"));
        QVERIFY(vm.migrationCanSwitch());

        // Switching brings the direct site back.
        vm.requestSwitchToDirect();
        QVERIFY(vm.confirmText().contains("come back: Old direct"));
        vm.confirmSwitch();
        QCOMPARE(vm.mode(), QStringLiteral("direct"));
        QCOMPARE(sites.rowCount(), 1);
        QVERIFY(vm.migrationText().isEmpty());
        QCOMPARE(m_db->preference("connection.migration_dismissed"), QStringLiteral("1"));
        sites.forgetDirectSites();
        resetPreferences();
    }

    void dismissingTheNoticeKeepsWhatWasSetAside() {
        m_sites->addSite("Old direct");
        resetPreferences();
        const QJsonArray legacy{QJsonObject{{"coordinator_url", "https://work.example"}}};
        m_db->setPreference("coordinator.connections",
                            QJsonDocument(legacy).toJson(QJsonDocument::Compact));
        CoordinatorManager coordinators(m_db);
        SiteManager sites(m_db, &coordinators);
        ConnectionViewModel vm(m_db, &sites, &coordinators);
        QVERIFY(!vm.migrationText().isEmpty());
        vm.dismissMigration();
        QVERIFY(vm.migrationText().isEmpty());
        QCOMPARE(sites.storedDirectSiteNames(), QStringList{"Old direct"});
        ConnectionViewModel again(m_db, &sites, &coordinators);
        QVERIFY(again.migrationText().isEmpty());
        coordinators.removeAll();
        sites.forgetDirectSites();
        resetPreferences();
    }

    void anEndpointIsCheckedInTheDialog() {
        FakeBackendServer a(QFINDTESTDATA("../e2e/scenario.json"), 0);
        FakeBackendServer same(QFINDTESTDATA("../e2e/scenario.json"), 0);
        FakeBackendServer other(QFINDTESTDATA("../e2e/scenario.json"), 0);
        other.setDeployment("dep-other", "https://coordinator.other.example");
        QVERIFY(m_vm->addCoordinator(a.url()));
        QTRY_VERIFY_WITH_TIMEOUT(!m_coordinators->deploymentId().isEmpty(), 5000);

        m_vm->openEndpointDialog();
        m_vm->addEndpoint(other.url());
        QVERIFY(m_vm->endpointChecking());
        QTRY_VERIFY_WITH_TIMEOUT(!m_vm->endpointChecking(), 5000);
        QCOMPARE(m_vm->endpointNotice(),
                 QStringLiteral("This server belongs to a different Coordinator."));
        QVERIFY(m_vm->endpointDialogOpen());

        m_vm->addEndpoint(same.url() + "/");
        QTRY_VERIFY_WITH_TIMEOUT(!m_vm->endpointDialogOpen(), 5000);
        QCOMPARE(m_coordinators->rowCount(), 2);
        m_vm->removeEndpoint(same.url());
        QCOMPARE(m_coordinators->rowCount(), 1);
        m_vm->removeEndpoint(a.url()); // the last one goes only with the Coordinator
        QCOMPARE(m_coordinators->rowCount(), 1);
    }
};

QTEST_MAIN(TestConnectionViewModel)
#include "tst_ConnectionViewModel.moc"
