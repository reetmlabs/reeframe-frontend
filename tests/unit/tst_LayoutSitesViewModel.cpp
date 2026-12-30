// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "AccountSitesViewModel.h"
#include "BackendClient.h"
#include "CameraModel.h"
#include "CommandRegistry.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "LayoutSitesViewModel.h"
#include "ShellViewModel.h"
#include "SiteCameraDirectory.h"
#include "SiteBadgeEditViewModel.h"
#include "SiteFacts.h"
#include "SiteManager.h"
#include "StatusInfoViewModel.h"
#include "TileLayoutModel.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QTimeZone>

// The sites of a layout that mixes sites: the status bar's summary, the
// "Sites in this layout" popup and signing in to each site, against fake
// direct sites that serve the same camera ids.
class TestLayoutSitesViewModel : public QObject {
    Q_OBJECT

    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;
    SiteCameraDirectory* m_dir = nullptr;
    TileLayoutModel* m_layout = nullptr;
    CommandRegistry* m_commands = nullptr;
    LayoutSitesViewModel* m_vm = nullptr;
    QList<FakeBackendServer*> m_servers;

    QString addSite(const QString& name, bool signIn) {
        auto* server = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
        m_servers.append(server);
        const QString id = m_sites->addSite(name);
        m_sites->addNode(id, server->url());
        if (signIn) {
            BackendClient* client = m_sites->clientForSite(id);
            client->signIn("admin", "e2e-password");
            [&]() { QTRY_VERIFY_WITH_TIMEOUT(client->hasSession(), 5000); }();
        }
        return id;
    }

    QVariant row(const QString& siteId, int role) const {
        for (int r = 0; r < m_vm->rowCount(); ++r)
            if (m_vm->index(r).data(LayoutSitesViewModel::SiteIdRole) == siteId)
                return m_vm->index(r).data(role);
        return {};
    }

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Layout Sites Tests"));
        m_db = new AppDatabase(this);
        m_db->setPreference("coordinator.deployment", {});
        for (const auto& site : m_db->loadSites())
            m_db->deleteSite(site.id);
        m_coordinators = new CoordinatorManager(m_db, this);
        m_sites = new SiteManager(m_db, m_coordinators, this);
        m_dir = new SiteCameraDirectory(m_sites, this);
        m_layout = new TileLayoutModel(m_db, this);
        m_commands = new CommandRegistry(this);
        { Command c; c.id = QStringLiteral("layout.sites"); m_commands->add(c); }
        m_vm = new LayoutSitesViewModel(m_layout, m_sites, m_dir, m_coordinators, m_commands, this);
    }

    void cleanup() {
        m_vm->closeSignIn();
        m_vm->closePopup();
        m_sites->forgetDirectSites();
        qDeleteAll(m_servers);
        m_servers.clear();
    }

    void aMixedLayoutSumsUpItsSitesAndSignsInToEach() {
        const QString a = addSite("Head office", true);
        const QString b = addSite("Depot East", false);
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(a));
        m_layout->setActiveSiteId(a);
        m_layout->setActiveProfileId(m_layout->createProfile("Wall " + a));
        QVERIFY(!m_vm->mixed());
        QVERIFY(m_vm->summaryText().isEmpty());

        const QString t1 = m_layout->addTile();
        const QString t2 = m_layout->addTile();
        const QString t3 = m_layout->addTile();
        m_layout->assignCamera(t1, "cam-front");
        m_layout->assignCamera(t2, "cam-front", b);
        m_layout->assignCamera(t3, "cam-yard", b);
        QVERIFY(m_vm->mixed());
        QCOMPARE(m_vm->rowCount(), 2);
        QCOMPARE(m_vm->index(0).data(LayoutSitesViewModel::SiteIdRole).toString(), a);
        QCOMPARE(row(b, LayoutSitesViewModel::SiteStateRole).toString(), QStringLiteral("signedOut"));
        QCOMPARE(row(b, LayoutSitesViewModel::SiteTilesTextRole).toString(), QStringLiteral("2 tiles"));
        QCOMPARE(row(a, LayoutSitesViewModel::SiteStateTextRole).toString(),
                 QStringLiteral("Signed in as admin"));
        QCOMPARE(m_vm->summaryText(), QStringLiteral("2 sites in this layout · 1 needs sign-in"));
        QVERIFY(m_vm->attention());

        // The status bar's command opens the popup.
        m_commands->trigger("layout.sites");
        QVERIFY(m_vm->popupOpen());

        // A wrong password says why, inline; the right one closes the dialog.
        m_vm->openSignIn();
        QVERIFY(m_vm->signInOpen());
        QVERIFY(!m_vm->popupOpen());
        m_vm->signIn(b, "admin", "wrong");
        QVERIFY(row(b, LayoutSitesViewModel::SiteBusyRole).toBool());
        QTRY_VERIFY_WITH_TIMEOUT(!row(b, LayoutSitesViewModel::SiteErrorRole).toString().isEmpty(),
                                 5000);
        QVERIFY(m_vm->signInOpen());
        m_vm->signIn(b, "admin", "e2e-password");
        QTRY_VERIFY_WITH_TIMEOUT(!m_vm->signInOpen(), 5000);
        QCOMPARE(row(b, LayoutSitesViewModel::SiteStateRole).toString(), QStringLiteral("ready"));
        QCOMPARE(m_vm->summaryText(), QStringLiteral("2 sites in this layout"));
        QVERIFY(!m_vm->attention());
    }

    void theStatusBarSumsUpTheLayoutInLive() {
        const QString a = addSite("Head office", true);
        const QString b = addSite("Depot East", false);
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(a));
        m_layout->setActiveSiteId(a);
        m_layout->setActiveProfileId(m_layout->createProfile("Status " + a));
        m_layout->assignCamera(m_layout->addTile(), "cam-front");
        m_layout->assignCamera(m_layout->addTile(), "cam-front", b);

        ShellViewModel shell(m_db, m_commands);
        CameraModel cameras(m_sites);
        StatusInfoViewModel status(m_sites, &cameras, nullptr, nullptr);
        status.setLayoutSites(m_vm, &shell);
        shell.setCurrentArea("live");
        QCOMPARE(status.siteIcon(), QStringLiteral("world"));
        QCOMPARE(status.siteCommand(), QStringLiteral("layout.sites"));
        QCOMPARE(status.siteText(), QStringLiteral("2 sites in this layout · 1 needs sign-in"));
        QCOMPARE(status.siteState(), QStringLiteral("warning"));
        // The signed-out site can't say what it records.
        QVERIFY(status.recordingText().endsWith(QStringLiteral(" · 1 site unknown")));

        // Elsewhere it names the active site again.
        shell.setCurrentArea("sites");
        QCOMPARE(status.siteIcon(), QStringLiteral("wifi"));
        QCOMPARE(status.siteCommand(), QStringLiteral("area.sites"));
        QVERIFY(!status.recordingText().contains(QStringLiteral("unknown")));
    }

    void aSiteFromTheCameraTreeJoinsTheDialogUntilItCloses() {
        const QString a = addSite("Head office", true);
        const QString c = addSite("Warehouse", false);
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(a));
        m_layout->setActiveSiteId(a);
        m_layout->setActiveProfileId(m_layout->createProfile("Tree " + a));
        m_vm->openSignIn(c);
        QCOMPARE(row(c, LayoutSitesViewModel::SiteTilesTextRole).toString(),
                 QStringLiteral("Not in this layout"));
        m_vm->closeSignIn();
        QVERIFY(!row(c, LayoutSitesViewModel::SiteIdRole).isValid());
    }

    // Banners above the grid: one per site with a problem, at most two, then
    // "+N more". The account list says who is signed in where.
    void bannersNameEachSiteWithAProblem() {
        AccountSitesViewModel account(m_sites);
        const QString a = addSite("Head office", true);
        const QString b = addSite("Depot East", false);
        const QString c = addSite("Warehouse", false);
        const QString d = addSite("Shop", true);
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(a));
        m_layout->setActiveSiteId(a);
        m_layout->setActiveProfileId(m_layout->createProfile("Banners " + a));
        m_layout->assignCamera(m_layout->addTile(), "cam-front");
        m_layout->assignCamera(m_layout->addTile(), "cam-front", b);
        m_layout->assignCamera(m_layout->addTile(), "cam-yard", b);
        QVERIFY(m_vm->banners().size() == 1);
        QVariantMap banner = m_vm->banners().first().toMap();
        QCOMPARE(banner["text"].toString(),
                 QStringLiteral("Depot East needs sign-in · 2 tiles in this layout"));
        QCOMPARE(banner["action"].toString(), QStringLiteral("signIn"));
        QVERIFY(m_vm->moreText().isEmpty());
        m_vm->runBannerAction(b);
        QVERIFY(m_vm->signInOpen());
        m_vm->closeSignIn();

        // An offline site: since when, and Retry now.
        m_layout->assignCamera(m_layout->addTile(), "cam-front", d);
        delete m_servers.takeLast();
        m_sites->checkHealth(d);
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->siteState(d), QStringLiteral("offline"), 10000);
        QCOMPARE(m_vm->banners().size(), 2);
        banner = m_vm->banners().at(1).toMap();
        QVERIFY(banner["text"].toString().startsWith(QStringLiteral("Shop is offline since ")));
        QVERIFY(banner["text"].toString().endsWith(QStringLiteral(" · 1 tile in this layout · retrying")));
        QCOMPARE(banner["actionText"].toString(), QStringLiteral("Retry now"));

        // A third site with a problem goes under "+1 more".
        m_layout->assignCamera(m_layout->addTile(), "cam-front", c);
        QCOMPARE(m_vm->banners().size(), 2);
        QCOMPARE(m_vm->moreText(), QStringLiteral("+1 more"));

        QCOMPARE(account.rowCount(), 4);
        QCOMPARE(account.summaryText(), QStringLiteral("Signed in to 2 of 4 sites"));
        QCOMPARE(account.missingCount(), 2);
    }

    // Short codes: 2 or 3 letters from the name, unique in the app.
    void shortCodesComeFromTheNameAndStayUnique() {
        QCOMPARE(SiteFacts::codeFor("HQ Building", {}), QStringLiteral("HQ"));
        QCOMPARE(SiteFacts::codeFor("Depot East", {}), QStringLiteral("DE"));
        QCOMPARE(SiteFacts::codeFor("Warehouse", {}), QStringLiteral("WA"));
        QCOMPARE(SiteFacts::codeFor("Depot East", {"DE"}), QStringLiteral("DEA"));
        QCOMPARE(SiteFacts::codeFor("Warehouse", {"WA", "WAR"}), QStringLiteral("WA2"));
        QCOMPARE(SiteFacts::palette().size(), 6);
    }

    // Badges, free space for Disk and the site's time zone, each from the
    // site's own client.
    void siteFactsGiveBadgesDiskAndTimeZone() {
        SiteFacts facts(m_db, m_sites);
        m_vm->setSiteFacts(&facts);
        const QString a = addSite("Head office", true);
        const QString b = addSite("Shop Altstadt", true);
        // A zone far from this computer's.
        const QByteArray far = QDateTime::currentDateTime().offsetFromUtc() == 14 * 3600
                                   ? "Pacific/Pago_Pago" : "Pacific/Kiritimati";
        m_servers.at(1)->setTimezone(QString::fromLatin1(far));
        m_servers.at(1)->setAvailableBytes(80'000'000'000);
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(a));
        m_layout->setActiveSiteId(a);
        m_layout->setActiveProfileId(m_layout->createProfile("Facts " + a));
        m_layout->assignCamera(m_layout->addTile(), "cam-front");
        m_layout->assignCamera(m_layout->addTile(), "cam-front", b);

        QCOMPARE(facts.shortCode(a), QStringLiteral("HO"));
        QCOMPARE(facts.shortCode(b), QStringLiteral("SA"));
        QVERIFY(facts.color(a) != facts.color(b));
        QCOMPARE(row(b, LayoutSitesViewModel::SiteCodeRole).toString(), QStringLiteral("SA"));
        facts.setShortCode(b, "shp");
        QCOMPARE(facts.shortCode(b), QStringLiteral("SHP"));
        QCOMPARE(m_db->preference("site.badges").contains("SHP"), true);
        facts.setShortCode(b, "");
        QCOMPARE(facts.shortCode(b), QStringLiteral("SA"));

        facts.refresh();
        QTRY_COMPARE_WITH_TIMEOUT(facts.freeBytes(b), qint64(80'000'000'000), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(facts.timeZone(b), QString::fromLatin1(far), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(facts.freeBytes(a), qint64(1'400'000'000'000), 5000);
        QCOMPARE(facts.otherTimeZone(b), QString::fromLatin1(far));
        // A zone at /system/health wins over the setting.
        m_servers.at(0)->setTimezone(QString::fromLatin1(far));
        m_servers.at(0)->setSystemTimezone(QTimeZone::systemTimeZoneId());
        facts.refresh();
        QTRY_COMPARE_WITH_TIMEOUT(facts.timeZone(a), QString::fromLatin1(QTimeZone::systemTimeZoneId()), 5000);
        QVERIFY(facts.otherTimeZone(a).isEmpty());
        // The remote time shows its zone after it; this computer's doesn't.
        const QString remote = facts.timestamp(QString::fromLatin1(far));
        QCOMPARE(remote.left(10), QDateTime::currentDateTime()
                                      .toTimeZone(QTimeZone(far)).toString("yyyy-MM-dd"));
        QVERIFY(remote.size() > 20);
        QCOMPARE(facts.timestamp({}).size(), 19);

        // Disk: the active site alone, or in Live with a mixed layout the site
        // with the least free space; under 5 % free is a danger.
        ShellViewModel shell(m_db, m_commands);
        CameraModel cameras(m_sites);
        StatusInfoViewModel status(m_sites, &cameras, nullptr, nullptr);
        status.setLayoutSites(m_vm, &shell);
        status.setSiteFacts(&facts);
        shell.setCurrentArea("sites");
        QCOMPARE(status.diskText(), QStringLiteral("1.4 TB free"));
        QCOMPARE(status.diskState(), QStringLiteral("ok"));
        shell.setCurrentArea("live");
        QCOMPARE(status.diskText(), QStringLiteral("Shop Altstadt 80 GB free"));
        QCOMPARE(status.diskState(), QStringLiteral("danger"));
        QCOMPARE(StatusInfoViewModel::formatBytes(2'500'000'000), QStringLiteral("2.5 GB"));
        m_vm->setSiteFacts(nullptr);
    }

    // Editing a badge in Sites: the code is checked as typed, saved through
    // SiteFacts, and "Use default" goes back to the app's choice.
    void aBadgeIsEditedCheckedAndSaved() {
        SiteFacts facts(m_db, m_sites);
        SiteBadgeEditViewModel edit(&facts, m_sites);
        const QString a = addSite("Head office", false);
        const QString b = addSite("Depot East", false);
        QCOMPARE(facts.shortCode(b), QStringLiteral("DE"));

        edit.open(b);
        QVERIFY(edit.isOpen());
        QCOMPARE(edit.siteName(), QStringLiteral("Depot East"));
        QCOMPARE(edit.code(), QStringLiteral("DE"));
        QVERIFY(edit.canSave());
        edit.setCode("d");
        QCOMPARE(edit.errorText(), QStringLiteral("Use 2 or 3 letters or digits"));
        edit.setCode("ho");
        QCOMPARE(edit.errorText(), QStringLiteral("Another site uses HO"));
        QVERIFY(!edit.canSave());
        edit.setCode("dep");
        const QColor pink = SiteFacts::palette().at(3);
        edit.setColor(pink);
        QVERIFY(edit.swatches().at(3).toMap().value("selected").toBool());
        edit.save();
        QVERIFY(!edit.isOpen());
        QCOMPARE(facts.shortCode(b), QStringLiteral("DEP"));
        QCOMPARE(facts.color(b), pink);
        QCOMPARE(facts.badges().value(b).toMap().value("code").toString(), QStringLiteral("DEP"));

        // Kept across restarts of the app.
        SiteFacts again(m_db, m_sites);
        QCOMPARE(again.shortCode(b), QStringLiteral("DEP"));

        edit.open(b);
        edit.useDefault();
        QCOMPARE(edit.code(), QStringLiteral("DE"));
        edit.save();
        QCOMPARE(facts.shortCode(b), QStringLiteral("DE"));
        QCOMPARE(facts.color(b), facts.defaultColor(b));
        QVERIFY(!facts.codeTaken("DE", b));
        QVERIFY(facts.codeTaken("HO", b));
        Q_UNUSED(a);
    }

    // Global search lists every site's cameras with their badge.
    void searchListsEverySitesCamerasWithTheirBadge() {
        SiteFacts facts(m_db, m_sites);
        const QString a = addSite("Head office", true);
        const QString b = addSite("Depot East", true);
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(a));
        CameraModel cameras(m_sites);
        cameras.insertTestCamera("cam-front", "Front Door");
        cameras.setSiteCameras(m_dir);
        cameras.setSiteFacts(&facts);
        QTRY_VERIFY_WITH_TIMEOUT(m_dir->searchableEntries().size() >= 2, 5000);
        const QVariantList entries = cameras.searchableEntries();
        QVariantMap local;
        QVariantMap remote;
        for (const QVariant& v : entries) {
            const QVariantMap e = v.toMap();
            if (e.value("id") == QStringLiteral("cam-front"))
                local = e;
            if (e.value("id") == b + QStringLiteral("/cam-front"))
                remote = e;
        }
        QCOMPARE(local.value("siteCode").toString(), QStringLiteral("HO"));
        QCOMPARE(remote.value("siteCode").toString(), QStringLiteral("DE"));
        QCOMPARE(remote.value("subtitle").toString(), QStringLiteral("Depot East"));
        QCOMPARE(m_dir->siteNames().value(b).toString(), QStringLiteral("Depot East"));
    }
};

QTEST_MAIN(TestLayoutSitesViewModel)
#include "tst_LayoutSitesViewModel.moc"
