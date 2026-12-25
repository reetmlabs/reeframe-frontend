// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "BackendClient.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "MultiSiteViewModel.h"
#include "SiteManager.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

// The direct-mode cap on multi-site actions, against three fake backends
// that report their own edition at GET /system/license.
class TestMultiSiteViewModel : public QObject {
    Q_OBJECT

    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;
    MultiSiteViewModel* m_vm = nullptr;
    QList<FakeBackendServer*> m_servers;
    QStringList m_ids;

    QString addSignedInSite(const QString& name, const QString& edition) {
        auto* server = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
        server->setEdition(edition);
        m_servers.append(server);
        const QString id = m_sites->addSite(name);
        m_sites->addNode(id, server->url());
        m_sites->clientForSite(id)->signIn("admin", "e2e-password");
        m_ids.append(id);
        return id;
    }

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Multi-site Tests"));
        m_db = new AppDatabase(this);
        m_db->setPreference("coordinator.deployment", {});
        for (const auto& site : m_db->loadSites())
            m_db->deleteSite(site.id);
        m_coordinators = new CoordinatorManager(m_db, this);
        m_sites = new SiteManager(m_db, m_coordinators, this);
        m_vm = new MultiSiteViewModel(m_sites, m_coordinators, this);
    }
    void cleanup() {
        m_vm->setGridSiteIds({});
        m_vm->dismissNotice();
        m_coordinators->removeAll();
        m_sites->forgetDirectSites();
        qDeleteAll(m_servers);
        m_servers.clear();
        m_ids.clear();
    }

    void oneOrTwoSitesAreNeverLimited() {
        const QString a = addSignedInSite("A", "community");
        const QString b = addSignedInSite("B", "community");
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->edition(a), QStringLiteral("community"), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->edition(b), QStringLiteral("community"), 5000);
        QVERIFY(m_vm->allows({a}));
        QVERIFY(m_vm->allows({a, b, a}));
        QVERIFY(m_vm->refusalFor({a, b}).isEmpty());
        // Two Community sites in one grid run under the testing label.
        QVERIFY(!m_vm->showsTestingLabel({a}));
        QVERIFY(m_vm->showsTestingLabel({a, b}));
    }

    void aThirdSiteNeedsProOnEverySite() {
        const QString a = addSignedInSite("A", "pro");
        const QString b = addSignedInSite("B", "pro");
        const QString c = addSignedInSite("C", "community");
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->edition(c), QStringLiteral("community"), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->edition(a), QStringLiteral("pro"), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->edition(b), QStringLiteral("pro"), 5000);
        QVERIFY(!m_vm->allows({a, b, c}));
        QVERIFY(m_vm->refusalFor({a, b, c}).contains("Reeframe Pro on every site"));
        QVERIFY(!m_vm->showsTestingLabel({a, b}));
        QVERIFY(m_vm->showsTestingLabel({a, c}));

        m_servers.at(2)->setEdition("pro");
        m_vm->refreshEditions();
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->edition(c), QStringLiteral("pro"), 5000);
        QVERIFY(m_vm->allows({a, b, c}));
        QVERIFY(!m_vm->showsTestingLabel({a, b, c}));
    }

    void theSiteAddedLastIsAskedOnceItSignsIn() {
        // Its node and session arrive after the site itself.
        const QString a = addSignedInSite("A", "pro");
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->edition(a), QStringLiteral("pro"), 5000);
    }

    void aSiteThatHasNotAnsweredCountsAsNotPro() {
        const QString a = addSignedInSite("A", "pro");
        const QString b = addSignedInSite("B", "pro");
        const QString c = m_sites->addSite("Signed out");
        m_sites->addNode(c, "http://127.0.0.1:1");
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->edition(b), QStringLiteral("pro"), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->edition(a), QStringLiteral("pro"), 5000);
        QVERIFY(m_vm->edition(c).isEmpty());
        QVERIFY(!m_vm->allows({a, b, c}));
    }

    void theGridRefusesAThirdSiteInlineAndShowsTheLabel() {
        const QString a = addSignedInSite("A", "community");
        const QString b = addSignedInSite("B", "community");
        const QString c = addSignedInSite("C", "community");
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->edition(c), QStringLiteral("community"), 5000);

        QVERIFY(m_vm->addToGrid(a));
        QVERIFY(!m_vm->gridLabelVisible());
        QVERIFY(m_vm->addToGrid(b));
        QVERIFY(m_vm->gridLabelVisible());
        QCOMPARE(m_vm->labelText(), QStringLiteral("Pro Feature, for testing only"));
        QSignalSpy notice(m_vm, &MultiSiteViewModel::noticeChanged);
        QVERIFY(!m_vm->addToGrid(c));
        QVERIFY(!m_vm->noticeText().isEmpty());
        QCOMPARE(m_vm->gridSiteIds(), (QStringList{a, b}));
        QCOMPARE(m_vm->learnMoreUrl(), QStringLiteral("https://reeframe.com/pro"));
        // A camera of a site already in the grid is never refused.
        QVERIFY(m_vm->addToGrid(a));
        QVERIFY(m_vm->noticeText().isEmpty());
        QCOMPARE(notice.count(), 2);
    }

    void coordinatorModeLeavesItToTheCoordinator() {
        QVERIFY(m_coordinators->addConnection("https://work.example"));
        QVERIFY(m_vm->allows({"s1", "s2", "s3", "s4"}));
        QVERIFY(!m_vm->showsTestingLabel({"s1", "s2", "s3"}));
    }
};

QTEST_MAIN(TestMultiSiteViewModel)
#include "tst_MultiSiteViewModel.moc"
