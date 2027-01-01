// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "BackendClient.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "LiveVideoSink.h"
#include "RestreamAuth.h"
#include "SiteManager.h"
#include "LiveSession.h"
#include "LiveSessions.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QtTest>

// A lease's failures, as a tile sees them.
struct LiveSignals {
    explicit LiveSignals(LiveLease* lease) : failed(lease, &LiveLease::failed) {}
    QSignalSpy failed;
};

// A tile's live video: WebRTC through the site's live sessions API first,
// the restream when that doesn't work, as the site's "Live video" setting
// says.
class tst_WebRtcFallback : public QObject {
    Q_OBJECT
    FakeBackendServer* m_server = nullptr;
    BackendClient* m_client = nullptr;
    const QString m_url = QStringLiteral("rtsp://127.0.0.1:1/cam-front/sub");
    const QString m_sessions = QStringLiteral("/live/sessions");

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS WebRTC Tests"));
    }

    void init() {
        m_server = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
        m_client = new BackendClient("n", QUrl(m_server->url()), this);
        m_client->signIn("admin", "e2e-password");
        QTRY_VERIFY(m_client->hasSession());
        RestreamAuth::bind(m_url, m_client);
    }
    void cleanup() {
        delete m_client;
        delete m_server;
    }

    void aSiteWithoutLiveSessionsPlaysTheRestreamAtOnce() {
        LiveVideoSink sink;
        sink.open(m_url);
        QCOMPARE(sink.transport(), QStringLiteral("webrtc"));
        QVERIFY(sink.transportNote().isEmpty());
        QTRY_COMPARE(sink.transport(), QStringLiteral("rtsp"));
        QVERIFY(sink.transportNote().contains("doesn't offer WebRTC"));
        QCOMPARE(m_server->requestCountFor(m_sessions), 1);

        // The next open tries WebRTC again.
        sink.close();
        QVERIFY(sink.transport().isEmpty());
        QVERIFY(sink.transportNote().isEmpty());
        sink.open(m_url);
        QCOMPARE(sink.transport(), QStringLiteral("webrtc"));
        QTRY_COMPARE(m_server->requestCountFor(m_sessions), 2);
        sink.close();
    }

    // Whichever comes first, the app's 3 s timer or the WebRTC stack giving
    // up on a connection that can't work, the restream takes over.
    void webRtcThatDoesNotConnectGivesWay() {
        m_server->setWebRtc("silent");
        LiveVideoSink sink;
        sink.open(m_url);
        QTRY_COMPARE(m_server->requestCountFor(m_sessions), 1);
        QTest::qWait(300);
        QCOMPARE(sink.transport(), QStringLiteral("webrtc"));
        QTRY_COMPARE_WITH_TIMEOUT(sink.transport(), QStringLiteral("rtsp"),
                                  LiveTransport::kConnectTimeoutMs + 2000);
        QVERIFY(sink.transportNote().contains("didn't connect"));
        // The session the server made is ended.
        QTRY_COMPARE(m_server->requestCountFor("/live/sessions/1"), 1);
        sink.close();
    }

    // Opening the stream a tile already plays keeps its session.
    void reopeningTheSameStreamKeepsTheSession() {
        m_server->setWebRtc("silent");
        LiveVideoSink sink;
        sink.open(m_url);
        sink.open(m_url);
        QTRY_COMPARE(m_server->requestCountFor(m_sessions), 1);
        QTest::qWait(300);
        QCOMPARE(m_server->requestCountFor(m_sessions), 1);
        sink.close();
    }

    // Tiles of one site share its session: nine take nine of its mids, and
    // twenty need a second session for the last four.
    void tilesShareTheSitesSessions_data() {
        QTest::addColumn<int>("tiles");
        QTest::addColumn<int>("sessions");
        QTest::newRow("9") << 9 << 1;
        QTest::newRow("20") << 20 << 2;
    }
    void tilesShareTheSitesSessions() {
        QFETCH(int, tiles);
        QFETCH(int, sessions);
        m_server->setWebRtc("silent");
        std::vector<std::unique_ptr<LiveVideoSink>> sinks;
        for (int i = 0; i < tiles; ++i) {
            const QString url = QString("rtsp://127.0.0.1:1/cam-%1/sub").arg(i);
            RestreamAuth::bind(url, m_client);
            sinks.push_back(std::make_unique<LiveVideoSink>());
            sinks.back()->open(url);
        }
        QTRY_COMPARE(m_server->requestCountFor(m_sessions), sessions);
        QCOMPARE(LiveSessions::of(m_client)->sessions().size(), sessions);
        QTest::qWait(300);
        QCOMPARE(m_server->requestCountFor(m_sessions), sessions);
        // The silent sessions never bring video: each tile falls back on its
        // own, and the sessions, left without tiles, end.
        QTRY_COMPARE_WITH_TIMEOUT(sinks.back()->transport(), QStringLiteral("rtsp"),
                                  LiveTransport::kConnectTimeoutMs + 2000);
        for (const auto& sink : sinks)
            QCOMPARE(sink->transport(), QStringLiteral("rtsp"));
        QTRY_VERIFY(LiveSessions::of(m_client)->sessions().isEmpty());
        for (int i = 1; i <= sessions; ++i)
            QTRY_COMPARE(m_server->requestCountFor(QString("/live/sessions/%1").arg(i)), 1);
    }

    // Another camera on a tile goes to the mid it holds, with no new offer.
    void anotherCameraOnATileKeepsTheSession() {
        m_server->setWebRtc("silent");
        const QString other = QStringLiteral("rtsp://127.0.0.1:1/cam-back/sub");
        RestreamAuth::bind(other, m_client);
        LiveVideoSink sink;
        sink.open(m_url);
        QTRY_COMPARE(m_server->requestCountFor(m_sessions), 1);
        sink.open(other);
        QTest::qWait(300);
        QCOMPARE(m_server->requestCountFor(m_sessions), 1);
        QCOMPARE(sink.transport(), QStringLiteral("webrtc"));
        sink.close();
    }

    // A session whose tiles went before its answer came ends the one the
    // server made, and the answer doesn't reach the session opened after it.
    void anAnswerForAClosedSessionIsDroppedAndItsSessionEnded() {
        m_server->setWebRtc("silent");
        std::unique_ptr<LiveLease> lease = LiveSessions::lease(m_client);
        std::unique_ptr<LiveSignals> spy;
        // The first offer reaches the server, which answers only after the
        // tile let go and another tile took a new session.
        bool restarted = false;
        connect(m_server, &FakeBackendServer::requestReceived, this,
                [&](const QString& method, const QString& path) {
                    if (method == "POST" && path == m_sessions && !restarted) {
                        restarted = true;
                        lease.reset();
                        QTimer::singleShot(50, this, [&] {
                            lease = LiveSessions::lease(m_client);
                            spy = std::make_unique<LiveSignals>(lease.get());
                        });
                    }
                });
        QTRY_COMPARE(m_server->requestCountFor(m_sessions), 2);
        QTRY_COMPARE(m_server->requestCountFor("/live/sessions/1"), 1);
        QTest::qWait(300);
        QVERIFY2(spy->failed.isEmpty(), spy->failed.isEmpty() ? "" : qPrintable(spy->failed.first().first().toString()));
        QCOMPARE(m_server->requestCountFor("/live/sessions/2"), 0);
        lease.reset();
        QTRY_COMPARE(m_server->requestCountFor("/live/sessions/2"), 1);
    }

    void rtspNeverAsksForWebRtc() {
        m_client->setLiveVideo(LiveTransport::Mode::Rtsp);
        LiveVideoSink sink;
        sink.open(m_url);
        QCOMPARE(sink.transport(), QStringLiteral("rtsp"));
        QTest::qWait(300);
        QCOMPARE(m_server->requestCountFor(m_sessions), 0);
        QVERIFY(sink.transportNote().isEmpty());
        sink.close();
    }

    void webRtcOnlyKeepsTryingWebRtc() {
        m_client->setLiveVideo(LiveTransport::Mode::WebRtcOnly);
        LiveVideoSink sink;
        QSignalSpy errors(&sink, &IVideoSink::streamError);
        sink.open(m_url);
        QTRY_VERIFY(errors.count() >= 1);
        QCOMPARE(sink.transport(), QStringLiteral("webrtc"));
        QVERIFY(sink.transportNote().isEmpty());
        // A retry offers again.
        QTRY_VERIFY(m_server->requestCountFor(m_sessions) >= 2);
        sink.close();
    }

    void aStreamWithoutASitePlaysTheRestream() {
        LiveVideoSink sink;
        sink.open(QStringLiteral("rtsp://10.9.9.9:8554/other/sub"));
        QCOMPARE(sink.transport(), QStringLiteral("rtsp"));
        QVERIFY(sink.transportNote().isEmpty());
        sink.close();
    }

    void theOfferGoesToTheSiteWithItsToken() {
        m_server->setWebRtc("silent");
        auto packets = std::make_shared<LivePackets>();
        auto lease = LiveSessions::lease(m_client);
        LiveSignals spy(lease.get());
        lease->start(LiveSession::streamFor(m_url), packets);
        QTRY_COMPARE(m_server->requestCountFor(m_sessions), 1);
        QVERIFY(lease->isAlive());
        lease.reset();
        QVERIFY(packets->isClosed());
        QTRY_COMPARE(m_server->requestCountFor("/live/sessions/1"), 1);
        QCOMPARE(spy.failed.count(), 0);
    }

    void aSignedOutClientIsRefused() {
        BackendClient stranger("x", QUrl(m_server->url()));
        auto lease = LiveSessions::lease(&stranger);
        LiveSignals spy(lease.get());
        lease->start(LiveSession::streamFor(m_url), std::make_shared<LivePackets>());
        QTRY_COMPARE(spy.failed.count(), 1);
        QVERIFY(spy.failed.first().at(0).toString().contains("401"));
        QCOMPARE(spy.failed.first().at(1).toBool(), false);
    }

    void theSettingIsKeptPerSiteAndReachesItsClients() {
        AppDatabase db;
        CoordinatorManager coordinators(&db);
        for (const QString& url : coordinators.urls())
            coordinators.removeConnection(url);
        QString siteId;
        {
            SiteManager sites(&db, &coordinators);
            siteId = sites.addSite("Yard");
            sites.addNode(siteId, m_server->url());
            QCOMPARE(sites.liveVideo(siteId), QStringLiteral("webrtc"));
            const int row = sites.siteIndexById(siteId);
            QCOMPARE(sites.data(sites.index(row), SiteManager::SiteLiveVideoRole).toString(),
                     QStringLiteral("webrtc"));
            QSignalSpy changed(&sites, &QAbstractItemModel::dataChanged);
            sites.setLiveVideo(siteId, "rtsp");
            QCOMPARE(changed.count(), 1);
            QCOMPARE(sites.data(sites.index(row), SiteManager::SiteLiveVideoRole).toString(),
                     QStringLiteral("rtsp"));
            QCOMPARE(sites.clientForSite(siteId)->liveVideo(), LiveTransport::Mode::Rtsp);
            // Unknown values fall back to the default.
            sites.setLiveVideo(siteId, "bogus");
            QCOMPARE(sites.liveVideo(siteId), QStringLiteral("webrtc"));
            sites.setLiveVideo(siteId, "webrtc-only");
        }
        // A new run reads it back, and its client starts with it.
        SiteManager again(&db, &coordinators);
        QCOMPARE(again.liveVideo(siteId), QStringLiteral("webrtc-only"));
        QCOMPARE(again.clientForSite(siteId)->liveVideo(), LiveTransport::Mode::WebRtcOnly);
        again.removeSite(siteId);
    }
};

QTEST_MAIN(tst_WebRtcFallback)
#include "tst_WebRtcFallback.moc"
