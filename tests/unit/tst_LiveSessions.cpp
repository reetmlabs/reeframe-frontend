// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "BackendClient.h"
#include "LiveLink.h"
#include "LivePackets.h"
#include "LiveSession.h"
#include "LiveSessions.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QtTest>

namespace {

// A link that keeps what the session sends and lets the test play the
// backend's part.
class FakeLink final : public LiveLink {
  public:
    QStringList mids;
    QList<QJsonObject> sent;
    QMap<QString, std::shared_ptr<LivePackets>> outlets;
    bool opened = false;
    bool closed = false;

    void open(BackendClient*, const QStringList& m) override {
        opened = true;
        mids = m;
    }
    void send(const QByteArray& message) override { sent.append(QJsonDocument::fromJson(message).object()); }
    // Like the real link, which has no video lines before open().
    void setOutlet(const QString& mid, std::shared_ptr<LivePackets> packets) override {
        if (opened)
            outlets[mid] = std::move(packets);
    }
    void close() override { closed = true; }
    // Started when the test plays as if video came.
    QElapsedTimer media;
    qint64 msSinceMedia() const override { return media.isValid() ? media.elapsed() : -1; }

    // The requests of one type, oldest first, without pings.
    QList<QJsonObject> requests(const QString& type) const {
        QList<QJsonObject> found;
        for (const QJsonObject& m : sent)
            if (m["type"].toString() == type)
                found.append(m);
        return found;
    }
    void reply(const QJsonObject& fields) {
        QJsonObject m = fields;
        m["v"] = 1;
        emit ctlMessage(QJsonDocument(m).toJson(QJsonDocument::Compact));
    }
    // What the backend says once the camera of the live.start with id plays.
    void plays(const QString& mid, int id, const QString& actual = "sub") {
        reply({{"id", id}, {"type", "quality.state"}, {"mid", mid}, {"actual", actual}, {"reason", "requested"}});
    }
    void up() {
        emit connected();
        emit ctlOpened();
    }
};

} // namespace

// The live sessions a site's tiles share: a mid per tile, a new session only
// when the mids are all taken, camera changes on the mid a tile holds, and
// when sessions close.
class tst_LiveSessions : public QObject {
    Q_OBJECT
    BackendClient* m_client = nullptr;
    QList<QPointer<FakeLink>> m_links;

    LiveSessions* pool() { return LiveSessions::of(m_client); }
    FakeLink* link(int i) { return m_links.value(i); }
    static std::shared_ptr<LivePackets> packets() { return std::make_shared<LivePackets>(); }

  private slots:
    void init() {
        m_links.clear();
        LiveSessions::setLinkFactory([this] {
            auto link = std::make_unique<FakeLink>();
            m_links.append(link.get());
            return link;
        });
        m_client = new BackendClient("site", QUrl("https://127.0.0.1:1"), this);
    }
    void cleanup() {
        delete m_client;
        LiveSessions::setLinkFactory({});
    }

    void tilesShareASessionUntilItsMidsAreTaken() {
        std::vector<std::unique_ptr<LiveLease>> tiles;
        for (int i = 0; i < 16; ++i)
            tiles.push_back(pool()->lease());
        QCOMPARE(pool()->sessions().size(), 1);
        QStringList mids;
        for (const auto& t : tiles)
            mids.append(t->mid());
        QCOMPARE(mids.first(), QStringLiteral("0"));
        QCOMPARE(mids.last(), QStringLiteral("15"));
        QCOMPARE(QSet<QString>(mids.begin(), mids.end()).size(), 16);

        for (int i = 0; i < 4; ++i)
            tiles.push_back(pool()->lease());
        QCOMPARE(pool()->sessions().size(), 2);
        QCOMPARE(tiles.back()->session(), pool()->sessions().at(1));
        QCOMPARE(tiles.back()->mid(), QStringLiteral("3"));
        // Each offers all its mids at once, on the next turn.
        QVERIFY(!link(0)->opened);
        QCoreApplication::processEvents();
        QCOMPARE(m_links.size(), 2);
        QCOMPARE(link(0)->mids.size(), LiveSession::kMaxMids);
        QVERIFY(link(1)->opened);
    }

    void aFreedMidGoesToTheNextTile() {
        auto a = pool()->lease();
        auto b = pool()->lease();
        auto c = pool()->lease();
        b.reset();
        auto d = pool()->lease();
        QCOMPARE(d->mid(), QStringLiteral("1"));
        QCOMPARE(pool()->sessions().size(), 1);
    }

    void startsWaitForCtlThenGoOutForEachMid() {
        auto a = pool()->lease();
        auto b = pool()->lease();
        a->start({"cam-a", "sub"}, packets());
        b->start({"cam-b", "main"}, packets());
        QCoreApplication::processEvents();
        QVERIFY(link(0)->sent.isEmpty());
        link(0)->up();
        const auto starts = link(0)->requests("live.start");
        QCOMPARE(starts.size(), 2);
        QCOMPARE(starts[0]["camera"].toString(), QStringLiteral("cam-a"));
        QCOMPARE(starts[0]["mid"].toString(), QStringLiteral("0"));
        QCOMPARE(starts[1]["camera"].toString(), QStringLiteral("cam-b"));
        QCOMPARE(starts[1]["mid"].toString(), QStringLiteral("1"));
        QCOMPARE(starts[1]["quality"].toString(), QStringLiteral("main"));
        // A tile that comes later starts at once.
        auto c = pool()->lease();
        c->start({"cam-c", "sub"}, packets());
        QCOMPARE(link(0)->requests("live.start").size(), 3);
        QTRY_VERIFY_WITH_TIMEOUT(!link(0)->requests("ping").isEmpty(), 1500);
    }

    void playingGoesToTheTileOfItsMid() {
        auto a = pool()->lease();
        auto b = pool()->lease();
        QSignalSpy playingA(a.get(), &LiveLease::playing);
        QSignalSpy playingB(b.get(), &LiveLease::playing);
        a->start({"cam-a", "sub"}, packets());
        b->start({"cam-b", "sub"}, packets());
        QCoreApplication::processEvents();
        link(0)->up();
        link(0)->plays("1", link(0)->requests("live.start")[1]["id"].toInt(), "sub");
        QCOMPARE(playingA.count(), 0);
        QCOMPARE(playingB.count(), 1);
    }

    // Another camera on a tile replaces it on the tile's mid: no new offer,
    // and the old camera's last frames don't reach the new one's decoder.
    void aSwapReplacesTheCameraOnTheSameMid() {
        auto tile = pool()->lease();
        const auto first = packets();
        tile->start({"cam-a", "sub"}, first);
        QCoreApplication::processEvents();
        link(0)->up();
        QCOMPARE(link(0)->outlets["0"], first);
        link(0)->plays("0", link(0)->requests("live.start")[0]["id"].toInt());

        const auto second = packets();
        tile->start({"cam-b", "sub"}, second);
        QVERIFY(first->isClosed());
        const auto starts = link(0)->requests("live.start");
        QCOMPARE(starts.size(), 2);
        QCOMPARE(starts[1]["camera"].toString(), QStringLiteral("cam-b"));
        QCOMPARE(starts[1]["mid"].toString(), QStringLiteral("0"));
        QCOMPARE(link(0)->outlets["0"], nullptr);
        // A notice for the old camera keeps the mid shut.
        link(0)->plays("0", starts[0]["id"].toInt(), "main");
        QCOMPARE(link(0)->outlets["0"], nullptr);
        link(0)->plays("0", starts[1]["id"].toInt());
        QCOMPARE(link(0)->outlets["0"], second);
        QCOMPARE(m_links.size(), 1);
        QVERIFY(link(0)->requests("live.stop").isEmpty());
    }

    void qualityAndStopGoToTheMid() {
        auto a = pool()->lease();
        auto b = pool()->lease();
        const auto bPackets = packets();
        a->start({"cam-a", "sub"}, packets());
        b->start({"cam-b", "sub"}, bPackets);
        QCoreApplication::processEvents();
        link(0)->up();
        b->setQuality("main");
        const auto set = link(0)->requests("quality.set");
        QCOMPARE(set.size(), 1);
        QCOMPARE(set[0]["mid"].toString(), QStringLiteral("1"));
        QCOMPARE(set[0]["quality"].toString(), QStringLiteral("main"));
        b.reset();
        QVERIFY(bPackets->isClosed());
        QCoreApplication::processEvents();
        const auto stops = link(0)->requests("live.stop");
        QCOMPARE(stops.size(), 1);
        QCOMPARE(stops[0]["mid"].toString(), QStringLiteral("1"));
    }

    // When a grid changes, its tiles let go of their mids and take them again
    // at once: live.start replaces what a mid showed, so no live.stop goes.
    void aMidTakenAgainAtOnceNeedsNoStop() {
        auto a = pool()->lease();
        a->start({"cam-a", "sub"}, packets());
        QCoreApplication::processEvents();
        link(0)->up();
        a.reset();
        auto b = pool()->lease();
        QCOMPARE(b->mid(), QStringLiteral("0"));
        b->start({"cam-b", "sub"}, packets());
        QCoreApplication::processEvents();
        QVERIFY(link(0)->requests("live.stop").isEmpty());
        QCOMPARE(link(0)->requests("live.start").size(), 2);
    }

    void aLateStartOnAFreeMidIsStopped() {
        auto a = pool()->lease();
        a->start({"cam-a", "sub"}, packets());
        QCoreApplication::processEvents();
        link(0)->up();
        const int id = link(0)->requests("live.start")[0]["id"].toInt();
        a.reset();
        QCoreApplication::processEvents();
        QCOMPARE(link(0)->requests("live.stop").size(), 1);
        link(0)->plays("0", id);
        QCOMPARE(link(0)->requests("live.stop").size(), 2);
    }

    void anErrorForAStartFailsOnlyItsTile() {
        auto a = pool()->lease();
        auto b = pool()->lease();
        QSignalSpy failedA(a.get(), &LiveLease::failed);
        QSignalSpy failedB(b.get(), &LiveLease::failed);
        a->start({"cam-a", "sub"}, packets());
        b->start({"nope", "sub"}, packets());
        QCoreApplication::processEvents();
        link(0)->up();
        const int id = link(0)->requests("live.start")[1]["id"].toInt();
        link(0)->reply({{"id", id}, {"type", "error"}, {"code", "unknown_camera"}, {"message", "no such camera"}});
        QCOMPARE(failedA.count(), 0);
        QCOMPARE(failedB.count(), 1);
        QVERIFY(failedB.first().at(0).toString().contains("no such camera"));
        QCOMPARE(failedB.first().at(2).toBool(), false);
        QVERIFY(a->isAlive());
        // A refused quality change isn't a failure.
        link(0)->reply({{"id", 999}, {"type", "error"}, {"code", "bad_message"}});
        QCOMPARE(failedA.count(), 0);
    }

    // A session that played and dropped tells all its tiles at once; the
    // next tile gets a new session.
    void aDropFailsEveryTileTogether() {
        std::vector<std::unique_ptr<LiveLease>> tiles;
        std::vector<std::unique_ptr<QSignalSpy>> spies;
        for (int i = 0; i < 3; ++i) {
            tiles.push_back(pool()->lease());
            tiles.back()->start({QString("cam-%1").arg(i), "sub"}, packets());
            spies.push_back(std::make_unique<QSignalSpy>(tiles.back().get(), &LiveLease::failed));
        }
        QCoreApplication::processEvents();
        link(0)->up();
        emit link(0)->failed("webrtc: the connection ended", false);
        for (const auto& spy : spies) {
            QCOMPARE(spy->count(), 1);
            QCOMPARE(spy->first().at(2).toBool(), true);
        }
        for (const auto& t : tiles)
            QVERIFY(!t->isAlive());
        QVERIFY(pool()->sessions().isEmpty());
        auto again = pool()->lease();
        QCOMPARE(again->mid(), QStringLiteral("0"));
        QCOMPARE(pool()->sessions().size(), 1);
        QCOMPARE(m_links.size(), 2);
    }

    // A session that hears nothing on ctl, as after a network move whose
    // media still goes to the old address, fails every tile together; one
    // that hears pongs stays.
    void aSessionThatHearsNothingFailsItsTilesTogether() {
        pool()->setSilenceTimeouts(2500, 6000);
        auto a = pool()->lease();
        auto b = pool()->lease();
        a->start({"cam-a", "sub"}, packets());
        b->start({"cam-b", "sub"}, packets());
        QSignalSpy failedA(a.get(), &LiveLease::failed);
        QSignalSpy failedB(b.get(), &LiveLease::failed);
        QCoreApplication::processEvents();
        link(0)->up();
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < 4000) {
            link(0)->reply({{"id", 1}, {"type", "pong"}});
            QTest::qWait(500);
        }
        QCOMPARE(failedA.count(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(failedA.count(), 1, 5000);
        QCOMPARE(failedB.count(), 1);
        QVERIFY(failedA.first().at(0).toString().contains("no reply"));
        QCOMPARE(failedA.first().at(2).toBool(), true);
        QVERIFY(pool()->sessions().isEmpty());
    }

    // After a network move video can come back seconds before ctl replies.
    void videoKeepsASessionWithoutCtlRepliesForAWhile() {
        pool()->setSilenceTimeouts(1500, 4000);
        auto a = pool()->lease();
        a->start({"cam-a", "sub"}, packets());
        QSignalSpy failed(a.get(), &LiveLease::failed);
        QCoreApplication::processEvents();
        link(0)->up();
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < 3000) {
            link(0)->media.start();
            QTest::qWait(200);
        }
        QCOMPARE(failed.count(), 0);
        while (failed.isEmpty() && clock.elapsed() < 7000) {
            link(0)->media.start();
            QTest::qWait(200);
        }
        QCOMPARE(failed.count(), 1);
        QVERIFY(clock.elapsed() >= 4000);
        QVERIFY(failed.first().at(0).toString().contains("no reply"));
    }

    void aRefusedOfferIsNoDrop() {
        auto a = pool()->lease();
        QSignalSpy failed(a.get(), &LiveLease::failed);
        QCoreApplication::processEvents();
        emit link(0)->failed("webrtc: the server answered 404", true);
        QCOMPARE(failed.count(), 1);
        QCOMPARE(failed.first().at(1).toBool(), true);
        QCOMPARE(failed.first().at(2).toBool(), false);
    }

    void aConnectedSessionWithoutTilesWaitsThenCloses() {
        pool()->setIdleTimeout(300);
        auto a = pool()->lease();
        a->start({"cam-a", "sub"}, packets());
        QCoreApplication::processEvents();
        link(0)->up();
        QPointer<LiveSession> session = a->session();
        QSignalSpy ended(session.data(), &LiveSession::ended);
        a.reset();
        QTest::qWait(100);
        QVERIFY(!link(0)->closed);
        // A tile within the wait keeps it.
        auto b = pool()->lease();
        QCOMPARE(b->session(), session.data());
        QTest::qWait(400);
        QVERIFY(!link(0)->closed);
        b.reset();
        QTRY_COMPARE(ended.count(), 1);
        QVERIFY(pool()->sessions().isEmpty());
        QTRY_VERIFY(session.isNull());
    }

    void aSessionThatNeverConnectedClosesAtOnce() {
        auto a = pool()->lease();
        QSignalSpy ended(a->session(), &LiveSession::ended);
        QCoreApplication::processEvents();
        a.reset();
        QTRY_COMPARE_WITH_TIMEOUT(ended.count(), 1, 200);
        QVERIFY(pool()->sessions().isEmpty());
    }

    // The backend takes at most 32 ctl messages a second.
    void messagesAreKeptUnderTheBackendsRate() {
        auto a = pool()->lease();
        a->start({"cam-a", "sub"}, packets());
        QCoreApplication::processEvents();
        link(0)->up();
        for (int i = 0; i < 20; ++i) {
            a->setQuality("main");
            a->setQuality("sub");
        }
        QCOMPARE(link(0)->sent.size(), LiveSession::kMaxMessagesPerSecond);
        QTRY_COMPARE_WITH_TIMEOUT(link(0)->requests("quality.set").size(), 40, 2500);
    }

    void eachSiteHasItsOwnSessions() {
        BackendClient other("other", QUrl("https://127.0.0.1:2"));
        auto a = LiveSessions::lease(m_client);
        auto b = LiveSessions::lease(&other);
        QVERIFY(a->session() != b->session());
        QCOMPARE(a->mid(), QStringLiteral("0"));
        QCOMPARE(b->mid(), QStringLiteral("0"));
        QVERIFY(!LiveSessions::lease(nullptr));
    }
};

QTEST_MAIN(tst_LiveSessions)
#include "tst_LiveSessions.moc"
