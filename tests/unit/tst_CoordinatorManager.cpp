// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "CoordinatorClient.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "SecretStore.h"
#include "SiteManager.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRestReply>
#include <QSignalSpy>
#include <QSet>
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


    void eachStartBeginsAtARandomEndpoint() {
        const QJsonObject saved{{"endpoints", QJsonArray{"https://a.example", "https://b.example"}},
                                {"deployment_id", "dep"}, {"issuer", "iss"}};
        m_db->setPreference("coordinator.deployment",
                            QJsonDocument(saved).toJson(QJsonDocument::Compact));
        QSet<QString> starts;
        for (int i = 0; i < 40 && starts.size() < 2; ++i)
            starts.insert(CoordinatorManager(m_db).activeEndpoint());
        QCOMPARE(starts, (QSet<QString>{"https://a.example", "https://b.example"}));
        m_db->setPreference("coordinator.deployment", {});
    }

    void signingOutAndRemovingTheCoordinatorOnlyForgetThisApp() {
        FakeBackendServer* a = server();
        QVERIFY(m_coordinators->addConnection(a->url()));
        m_coordinators->client()->signIn("admin", "e2e-password");
        QTRY_VERIFY_WITH_TIMEOUT(m_coordinators->hasSession(), 5000);
        m_coordinators->logout();
        QVERIFY(!m_coordinators->hasSession());

        m_coordinators->client()->signIn("admin", "e2e-password");
        QTRY_VERIFY_WITH_TIMEOUT(m_coordinators->hasSession(), 5000);
        m_coordinators->removeAll();
        // POST /logout would sign out every device: never sent for these.
        QTest::qWait(300);
        QVERIFY(!requestsTo(a).contains("POST /logout"));
    }

    void signingOutOnAllDevicesRevokesEverySession() {
        FakeBackendServer* a = server();
        QVERIFY(m_coordinators->addConnection(a->url()));
        m_coordinators->client()->signIn("admin", "e2e-password");
        QTRY_VERIFY_WITH_TIMEOUT(m_coordinators->hasSession(), 5000);
        QSignalSpy done(m_coordinators, &CoordinatorManager::signedOutAllDevices);
        m_coordinators->signOutAllDevices();
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 5000);
        QVERIFY(!m_coordinators->hasSession());
        QCOMPARE(requestsTo(a).count("POST /logout"), 1);
    }

    void aRefreshStoresTheRotatedRefreshToken() {
        FakeBackendServer* a = server();
        QVERIFY(m_coordinators->addConnection(a->url()));
        m_coordinators->client()->signIn("admin", "e2e-password");
        QTRY_VERIFY_WITH_TIMEOUT(m_coordinators->hasSession(), 5000);
        const QString first = m_db->secrets()->value("coordinator.refresh_token");
        QVERIFY(!first.isEmpty());
        QSignalSpy changed(m_coordinators->client(), &CoordinatorClient::sessionChanged);
        m_coordinators->client()->refreshAccessToken();
        QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 1, 5000);
        const QString rotated = m_db->secrets()->value("coordinator.refresh_token");
        QVERIFY(!rotated.isEmpty());
        QVERIFY(rotated != first);
        QCOMPARE(m_coordinators->client()->refreshToken(), rotated);
        QCOMPARE(m_db->secrets()->value("coordinator.access_token"),
                 m_coordinators->client()->accessToken());
        // The next refresh sends the rotated token.
        m_coordinators->client()->refreshAccessToken();
        QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 2, 5000);
        QVERIFY(m_coordinators->hasSession());
        QVERIFY(m_db->secrets()->value("coordinator.refresh_token") != rotated);
    }

    void concurrentRefreshesSendOneRequest() {
        FakeBackendServer* a = server();
        QVERIFY(m_coordinators->addConnection(a->url()));
        CoordinatorClient* client = m_coordinators->client();
        client->signIn("admin", "e2e-password");
        QTRY_VERIFY_WITH_TIMEOUT(m_coordinators->hasSession(), 5000);
        const QString before = client->refreshToken();

        int waited = 0;
        int renewed = 0;
        int sitesStatus = 0;
        client->refreshAccessToken();
        for (int i = 0; i < 3; ++i)
            client->refreshThen(this, [&](bool ok) {
                ++waited;
                renewed += ok ? 1 : 0;
            });
        // A request made meanwhile waits for the refresh, then goes out with
        // the new access token.
        client->get("/me/sites", this, [&](QRestReply& reply) { sitesStatus = reply.httpStatus(); });
        QTRY_COMPARE_WITH_TIMEOUT(waited, 3, 5000);
        QCOMPARE(renewed, 3);
        QTRY_COMPARE_WITH_TIMEOUT(sitesStatus, 200, 5000);
        const QStringList requests = requestsTo(a);
        QCOMPARE(requests.count("POST /refresh"), 1);
        QVERIFY(requests.lastIndexOf("POST /refresh") < requests.lastIndexOf("GET /me/sites"));
        QVERIFY(client->refreshToken() != before);
        QCOMPARE(m_db->secrets()->value("coordinator.refresh_token"), client->refreshToken());
    }

    void aRequestRefusedFor401IsRepeatedOnceAfterARefresh() {
        FakeBackendServer* a = server();
        QVERIFY(m_coordinators->addConnection(a->url()));
        // An access token the fake never issued, not yet expired.
        const QByteArray claims =
            QJsonDocument(QJsonObject{{"exp", QDateTime::currentSecsSinceEpoch() + 3600}})
                .toJson(QJsonDocument::Compact)
                .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        CoordinatorClient* client = m_coordinators->client();
        client->restoreSession("admin", "e30." + QString::fromLatin1(claims) + ".sig", "refresh-old");
        int status = 0;
        int answers = 0;
        client->get("/me/sites?probe=1", this, [&](QRestReply& reply) {
            status = reply.httpStatus();
            ++answers;
        });
        QTRY_COMPARE_WITH_TIMEOUT(answers, 1, 5000);
        QCOMPARE(status, 200);
        const QStringList requests = requestsTo(a);
        QCOMPARE(requests.count("POST /refresh"), 1);
        QCOMPARE(requests.count("GET /me/sites?probe=1"), 2);
        QVERIFY(client->refreshToken() != QStringLiteral("refresh-old"));
    }

    void aRefusedRefreshEndsTheSignInWithAReason() {
        FakeBackendServer* a = server();
        QVERIFY(m_coordinators->addConnection(a->url()));
        CoordinatorClient* client = m_coordinators->client();
        client->signIn("admin", "e2e-password");
        QTRY_VERIFY_WITH_TIMEOUT(m_coordinators->hasSession(), 5000);
        QVERIFY(client->endedReason().isEmpty());
        // Signed out elsewhere: the Coordinator refuses the refresh token.
        bool ended = false;
        client->post("/__fake/coordinator/end-sign-in", {}, this, [&](QRestReply&) { ended = true; });
        QTRY_VERIFY_WITH_TIMEOUT(ended, 5000);
        QSignalSpy failed(client, &CoordinatorClient::refreshFailed);
        QSignalSpy sessions(m_coordinators, &CoordinatorManager::sessionsChanged);
        bool renewed = true;
        client->refreshThen(this, [&](bool ok) { renewed = ok; });
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 5000);
        QVERIFY(!renewed);
        QVERIFY(!m_coordinators->hasSession());
        QVERIFY(!client->endedReason().isEmpty());
        QVERIFY(sessions.count() >= 1);
        QVERIFY(m_db->secrets()->value("coordinator.refresh_token").isEmpty());
        QVERIFY(m_db->secrets()->value("coordinator.access_token").isEmpty());
        QCOMPARE(requestsTo(a).count("POST /refresh"), 1);
        // Signing in again clears the reason.
        client->signIn("admin", "e2e-password");
        QTRY_VERIFY_WITH_TIMEOUT(m_coordinators->hasSession(), 5000);
        QVERIFY(client->endedReason().isEmpty());
    }

    void reusingAReplacedRefreshTokenEndsTheSignIn() {
        FakeBackendServer* a = server();
        QVERIFY(m_coordinators->addConnection(a->url()));
        CoordinatorClient* client = m_coordinators->client();
        bool set = false;
        client->post("/__fake/coordinator/grace", QJsonDocument(QJsonObject{{"seconds", 0}}), this,
                     [&](QRestReply&) { set = true; });
        QTRY_VERIFY_WITH_TIMEOUT(set, 5000);
        client->signIn("admin", "e2e-password");
        QTRY_VERIFY_WITH_TIMEOUT(m_coordinators->hasSession(), 5000);
        const QString replaced = client->refreshToken();
        QSignalSpy changed(client, &CoordinatorClient::sessionChanged);
        client->refreshAccessToken();
        QTRY_COMPARE_WITH_TIMEOUT(changed.count(), 1, 5000);
        QVERIFY(client->refreshToken() != replaced);
        // A copy of the replaced token, used after the grace time.
        QTest::qWait(20);
        client->restoreSession("admin", client->accessToken(), replaced);
        QSignalSpy failed(client, &CoordinatorClient::refreshFailed);
        client->refreshAccessToken();
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 5000);
        QVERIFY(!m_coordinators->hasSession());
        QVERIFY(!client->endedReason().isEmpty());
    }

    void anUnreachableCoordinatorKeepsTheSignIn() {
        FakeBackendServer* a = server();
        QVERIFY(m_coordinators->addConnection(a->url()));
        CoordinatorClient* client = m_coordinators->client();
        client->signIn("admin", "e2e-password");
        QTRY_VERIFY_WITH_TIMEOUT(m_coordinators->hasSession(), 5000);
        const QString refresh = client->refreshToken();
        delete a;
        QSignalSpy failed(client, &CoordinatorClient::refreshFailed);
        client->refreshAccessToken();
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 15000);
        QVERIFY(m_coordinators->hasSession());
        QVERIFY(client->endedReason().isEmpty());
        QCOMPARE(m_db->secrets()->value("coordinator.refresh_token"), refresh);
    }

    void anExpiredAccessTokenIsRefreshedBeforeSigningOutEverywhere() {
        FakeBackendServer* a = server();
        QVERIFY(m_coordinators->addConnection(a->url()));
        // A JWT whose exp is in the past; the fake never issued it.
        const QByteArray claims =
            QJsonDocument(QJsonObject{{"exp", QDateTime::currentSecsSinceEpoch() - 60}})
                .toJson(QJsonDocument::Compact)
                .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        m_coordinators->client()->restoreSession("admin", "e30." + QString::fromLatin1(claims) +
                                                              ".sig",
                                                 "refresh-1");
        QSignalSpy done(m_coordinators, &CoordinatorManager::signedOutAllDevices);
        m_coordinators->signOutAllDevices();
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 5000);
        const QStringList requests = requestsTo(a);
        QVERIFY(requests.indexOf("POST /refresh") >= 0);
        QVERIFY(requests.indexOf("POST /refresh") < requests.indexOf("POST /logout"));
        QVERIFY(!m_coordinators->hasSession());
    }
};

QTEST_MAIN(TestCoordinatorManager)
#include "tst_CoordinatorManager.moc"
