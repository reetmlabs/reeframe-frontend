// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "BackendClient.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "LiveVideoSink.h"
#include "RestreamAuth.h"
#include "SiteManager.h"
#include "WhepSession.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QtTest>

// A tile's live video: WebRTC through the site's WHEP endpoint first, the
// restream when that doesn't work, as the site's "Live video" setting says.
class tst_WebRtcFallback : public QObject {
    Q_OBJECT
    FakeBackendServer* m_server = nullptr;
    BackendClient* m_client = nullptr;
    const QString m_url = QStringLiteral("rtsp://127.0.0.1:1/cam-front/sub");
    const QString m_whep = QStringLiteral("/whep/cam-front/sub");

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

    void aSiteWithoutWhepPlaysTheRestreamAtOnce() {
        LiveVideoSink sink;
        sink.open(m_url);
        QCOMPARE(sink.transport(), QStringLiteral("webrtc"));
        QVERIFY(sink.transportNote().isEmpty());
        QTRY_COMPARE(sink.transport(), QStringLiteral("rtsp"));
        QVERIFY(sink.transportNote().contains("doesn't offer WebRTC"));
        QCOMPARE(m_server->requestCountFor(m_whep), 1);

        // The next open tries WebRTC again.
        sink.close();
        QVERIFY(sink.transport().isEmpty());
        QVERIFY(sink.transportNote().isEmpty());
        sink.open(m_url);
        QCOMPARE(sink.transport(), QStringLiteral("webrtc"));
        QTRY_COMPARE(m_server->requestCountFor(m_whep), 2);
        sink.close();
    }

    // Whichever comes first, the app's 3 s timer or the WebRTC stack giving
    // up on a connection that can't work, the restream takes over.
    void webRtcThatDoesNotConnectGivesWay() {
        m_server->setWhep("silent");
        LiveVideoSink sink;
        sink.open(m_url);
        QTRY_COMPARE(m_server->requestCountFor(m_whep), 1);
        QTest::qWait(300);
        QCOMPARE(sink.transport(), QStringLiteral("webrtc"));
        QTRY_COMPARE_WITH_TIMEOUT(sink.transport(), QStringLiteral("rtsp"),
                                  LiveTransport::kConnectTimeoutMs + 2000);
        QVERIFY(sink.transportNote().contains("didn't connect"));
        // The session the server made is ended.
        QTRY_COMPARE(m_server->requestCountFor("/whep/session/1"), 1);
        sink.close();
    }

    void rtspNeverAsksForWebRtc() {
        m_client->setLiveVideo(LiveTransport::Mode::Rtsp);
        LiveVideoSink sink;
        sink.open(m_url);
        QCOMPARE(sink.transport(), QStringLiteral("rtsp"));
        QTest::qWait(300);
        QCOMPARE(m_server->requestCountFor(m_whep), 0);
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
        QTRY_VERIFY(m_server->requestCountFor(m_whep) >= 2);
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
        m_server->setWhep("silent");
        auto packets = std::make_shared<LivePackets>();
        WhepSession session;
        QSignalSpy failed(&session, &WhepSession::failed);
        session.start(m_client, m_whep, packets);
        QTRY_COMPARE(m_server->requestCountFor(m_whep), 1);
        QVERIFY(session.running());
        session.stop();
        QVERIFY(packets->isClosed());
        QTRY_COMPARE(m_server->requestCountFor("/whep/session/1"), 1);
        QCOMPARE(failed.count(), 0);
    }

    void aSignedOutClientIsRefused() {
        BackendClient stranger("x", QUrl(m_server->url()));
        WhepSession session;
        QSignalSpy failed(&session, &WhepSession::failed);
        session.start(&stranger, m_whep, std::make_shared<LivePackets>());
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(failed.first().at(0).toString().contains("401"));
        QCOMPARE(failed.first().at(1).toBool(), false);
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
