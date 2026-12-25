// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "CoordinatorClient.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "SiteManager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRestReply>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

// One Coordinator deployment reached at several endpoints, against fake
// endpoints of the same deployment and of another one.
class TestCoordinatorManager : public QObject {
    Q_OBJECT

    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;

    FakeBackendServer* server(const QString& deploymentId = QStringLiteral("dep-e2e-work"),
                              const QString& issuer =
                                  QStringLiteral("https://coordinator.work.example")) {
        auto* s = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
        s->setDeployment(deploymentId, issuer);
        return s;
    }

    // The answer to addEndpoint(url): "" when added.
    QString addEndpoint(const QString& url) {
        QSignalSpy checked(m_coordinators, &CoordinatorManager::endpointChecked);
        m_coordinators->addEndpoint(url);
        [&]() { QTRY_COMPARE_WITH_TIMEOUT(checked.count(), 1, 10000); }();
        return checked.isEmpty() ? QStringLiteral("no answer") : checked.first().at(1).toString();
    }

    QStringList requestsTo(FakeBackendServer* s) {
        QStringList paths;
        bool done = false;
        CoordinatorClient probe(QUrl(s->url()));
        probe.get("/__fake/requests", this, [&](QRestReply& reply) {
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
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Coordinator Tests"));
        m_db = new AppDatabase(this);
        m_db->setPreference("coordinator.deployment", {});
        m_db->setPreference("coordinator.connections", {});
        m_db->setPreference("coordinator.set_aside", {});
        m_coordinators = new CoordinatorManager(m_db, this);
        m_sites = new SiteManager(m_db, m_coordinators, this);
    }
    void cleanup() { m_coordinators->removeAll(); }

    void aSecondDifferentCoordinatorIsNotOffered() {
        QVERIFY(m_coordinators->addConnection("https://a.example/"));
        QCOMPARE(m_coordinators->urls(), QStringList{"https://a.example"});
        QVERIFY(m_coordinators->addConnection("https://a.example"));
        QVERIFY(!m_coordinators->addConnection("https://b.example"));
        QCOMPARE(m_coordinators->rowCount(), 1);
        QVERIFY(m_coordinators->clientFor("https://b.example") == nullptr);
        QVERIFY(m_coordinators->clientFor("https://a.example") == m_coordinators->client());
    }

    void anEndpointOfTheSameDeploymentIsAdded() {
        auto* a = server();
        auto* b = server();
        QVERIFY(m_coordinators->addConnection(a->url()));
        QTRY_COMPARE_WITH_TIMEOUT(m_coordinators->deploymentId(), QStringLiteral("dep-e2e-work"),
                                  5000);
        QCOMPARE(m_coordinators->issuer(), QStringLiteral("https://coordinator.work.example"));
        QCOMPARE(addEndpoint(b->url()), QString());
        QCOMPARE(m_coordinators->urls(), (QStringList{a->url(), b->url()}));
        QVERIFY(m_coordinators->clientFor(b->url()) == m_coordinators->client());
        QVERIFY(addEndpoint(b->url()).contains("already"));
        delete a;
        delete b;
    }

    void anEndpointOfAnotherDeploymentIsRefused() {
        auto* a = server();
        auto* other = server("dep-other", "https://coordinator.other.example");
        auto* sameIdOtherIssuer = server("dep-e2e-work", "https://elsewhere.example");
        QVERIFY(m_coordinators->addConnection(a->url()));
        QTRY_VERIFY_WITH_TIMEOUT(!m_coordinators->deploymentId().isEmpty(), 5000);
        QCOMPARE(addEndpoint(other->url()),
                 QStringLiteral("This server belongs to a different Coordinator."));
        QCOMPARE(addEndpoint(sameIdOtherIssuer->url()),
                 QStringLiteral("This server belongs to a different Coordinator."));
        QCOMPARE(m_coordinators->rowCount(), 1);
        delete a;
        delete other;
        delete sameIdOtherIssuer;
    }

    void anEndpointThatCannotBeVerifiedIsRefused() {
        auto* a = server();
        auto* silent = server({}, {});
        QVERIFY(m_coordinators->addConnection(a->url()));
        QTRY_VERIFY_WITH_TIMEOUT(!m_coordinators->deploymentId().isEmpty(), 5000);
        QVERIFY(addEndpoint(silent->url()).startsWith("Can't verify"));
        QVERIFY(addEndpoint("http://127.0.0.1:1").startsWith("Couldn't reach"));
        QCOMPARE(m_coordinators->rowCount(), 1);
        delete a;
        delete silent;
    }

    void aHeldDeploymentThatCannotBeVerifiedRefusesEndpoints() {
        auto* silent = server({}, {});
        auto* b = server();
        QVERIFY(m_coordinators->addConnection(silent->url()));
        QTest::qWait(200);
        QVERIFY(m_coordinators->deploymentId().isEmpty());
        QVERIFY(addEndpoint(b->url()).startsWith("Can't verify"));
        QCOMPARE(m_coordinators->rowCount(), 1);
        delete silent;
        delete b;
    }

    void losingAnEndpointKeepsTheSitesAndFailsOver() {
        auto* a = server();
        auto* b = server();
        QVERIFY(m_coordinators->addConnection(a->url()));
        QTRY_VERIFY_WITH_TIMEOUT(!m_coordinators->deploymentId().isEmpty(), 5000);
        QCOMPARE(addEndpoint(b->url()), QString());
        m_coordinators->client()->signIn("admin", "e2e-password");
        QTRY_COMPARE_WITH_TIMEOUT(m_sites->rowCount(), 3, 5000);
        QCOMPARE(m_coordinators->activeEndpoint(), a->url());

        // Endpoint A goes away: the list stays, and the next request moves
        // to B with the same session.
        delete a;
        QCOMPARE(m_sites->rowCount(), 3);
        QSignalSpy moved(m_coordinators, &CoordinatorManager::activeEndpointChanged);
        m_sites->refreshCoordinatorSites();
        QTRY_COMPARE_WITH_TIMEOUT(m_coordinators->activeEndpoint(), b->url(), 10000);
        QVERIFY(moved.count() >= 1);
        QTRY_VERIFY_WITH_TIMEOUT(requestsTo(b).contains("GET /me/sites"), 5000);
        QCOMPARE(m_sites->rowCount(), 3);
        QVERIFY(m_coordinators->hasSession());
        QCOMPARE(m_sites->siteIndexById("site-hq"), 0);
        delete b;
    }

    void removingOneEndpointKeepsTheDeployment() {
        QVERIFY(m_coordinators->addConnection("https://a.example"));
        m_coordinators->setDeploymentForTest("dep-x", "iss-x");
        m_coordinators->setSession("https://a.example", "tok", "ref", "admin");
        QSignalSpy mode(m_coordinators, &CoordinatorManager::modeChanged);
        m_coordinators->removeConnection("https://nope.example");
        QVERIFY(m_coordinators->isCoordinatorMode());
        m_coordinators->removeConnection("https://a.example");
        QVERIFY(!m_coordinators->isCoordinatorMode());
        QVERIFY(!m_coordinators->hasSession());
        QVERIFY(m_coordinators->deploymentId().isEmpty());
        QCOMPARE(mode.count(), 1);
    }

    void anOlderListOfCoordinatorsKeepsTheFirstAndSetsTheRestAside() {
        m_coordinators->removeAll();
        const QJsonArray legacy{
            QJsonObject{{"coordinator_url", "https://work.example"}, {"access_token", "t"},
                        {"refresh_token", "r"}, {"username", "ana"}},
            QJsonObject{{"coordinator_url", "https://home.example"}},
            QJsonObject{{"coordinator_url", "https://lab.example"}}};
        m_db->setPreference("coordinator.deployment", {});
        m_db->setPreference("coordinator.connections",
                            QJsonDocument(legacy).toJson(QJsonDocument::Compact));
        CoordinatorManager migrated(m_db);
        QCOMPARE(migrated.urls(), QStringList{"https://work.example"});
        QVERIFY(migrated.hasSession());
        QCOMPARE(migrated.username(), QStringLiteral("ana"));
        QCOMPARE(migrated.setAsideUrls(),
                 (QStringList{"https://home.example", "https://lab.example"}));
        QVERIFY(m_db->preference("coordinator.connections").isEmpty());

        // Read again from what was saved.
        CoordinatorManager reloaded(m_db);
        QCOMPARE(reloaded.urls(), QStringList{"https://work.example"});
        QCOMPARE(reloaded.setAsideUrls().size(), 2);
        reloaded.clearSetAside();
        reloaded.removeAll();
        QCOMPARE(CoordinatorManager(m_db).setAsideUrls().size(), 0);
    }
};

QTEST_MAIN(TestCoordinatorManager)
#include "tst_CoordinatorManager.moc"
