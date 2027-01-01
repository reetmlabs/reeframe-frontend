// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "BackendClient.h"
#include "LiveDecoder.h"
#include "LivePackets.h"
#include "LiveSession.h"
#include "LiveSessions.h"

#include <QFile>
#include <algorithm>
#include <vector>
#include <QSignalSpy>
#include <rtc/rtc.hpp>
#include <QtTest>

// Plays a camera over a live session of a real backend (0.4.2 or later) into
// the decoder, then switches it to its other stream, and plays it on two
// mids of one session at once. Skipped unless
// REEFRAME_LIVE_BACKEND names the backend (https://127.0.0.1:8080),
// REEFRAME_LIVE_LOGIN its user as name:password, and REEFRAME_LIVE_CAMERA a
// camera's id, whose main and sub streams differ in size. The backend's
// certificate is trusted as shown; REEFRAME_RTC_LOG prints libdatachannel's log.
class tst_LiveSessionReal : public QObject {
    Q_OBJECT
    BackendClient* m_client = nullptr;
    QString m_camera;

    // Takes every frame the decoder offers, as the video sink does, so that
    // it keeps offering them; frames(count) waits for count more.
    struct Frames {
        LiveDecoder& decoder;
        QVideoFrame last;
        int taken = 0;
        QMetaObject::Connection c = QObject::connect(&decoder, &LiveDecoder::frameReady, &decoder, [this] {
            last = decoder.takeFrame();
            ++taken;
        });
        ~Frames() { QObject::disconnect(c); }
        // Waits until a frame of another size than size comes.
        QVideoFrame resized(QSize size) {
            QTest::qWaitFor([&] { return last.isValid() && last.size() != size; }, 10000);
            return last.isValid() && last.size() != size ? last : QVideoFrame();
        }
        QVideoFrame more(int count) {
            const int until = taken + count;
            QTest::qWaitFor([&] { return taken >= until; }, 10000);
            return taken >= until ? last : QVideoFrame();
        }
    };

  private slots:
    void initTestCase() {
        const QString base = qEnvironmentVariable("REEFRAME_LIVE_BACKEND");
        const QString login = qEnvironmentVariable("REEFRAME_LIVE_LOGIN");
        m_camera = qEnvironmentVariable("REEFRAME_LIVE_CAMERA");
        if (base.isEmpty() || login.isEmpty() || m_camera.isEmpty())
            QSKIP("set REEFRAME_LIVE_BACKEND, REEFRAME_LIVE_LOGIN and REEFRAME_LIVE_CAMERA");
        if (qEnvironmentVariableIsSet("REEFRAME_RTC_LOG"))
            rtc::InitLogger(rtc::LogLevel::Verbose);
        m_client = new BackendClient("live", QUrl(base), this);
        m_client->checkHealth();
        QTRY_VERIFY_WITH_TIMEOUT(!m_client->serverFingerprint().isEmpty(), 10000);
        m_client->trustServer();
        m_client->signIn(login.section(':', 0, 0), login.section(':', 1));
        QTRY_VERIFY_WITH_TIMEOUT(m_client->hasSession(), 10000);
    }

    void aCameraPlaysAndSwitchesQuality() {
        auto packets = std::make_shared<LivePackets>();
        LiveDecoder decoder;
        QSignalSpy decodeFailed(&decoder, &LiveDecoder::failed);
        Frames frames{decoder};
        decoder.start(packets);

        auto lease = LiveSessions::lease(m_client);
        QSignalSpy connected(lease.get(), &LiveLease::connected);
        QSignalSpy playing(lease.get(), &LiveLease::playing);
        QSignalSpy failed(lease.get(), &LiveLease::failed);
        QElapsedTimer clock;
        clock.start();
        lease->start({m_camera, "sub"}, packets);

        QTRY_VERIFY_WITH_TIMEOUT(connected.count() == 1 || failed.count() > 0, 10000);
        QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed.first().first().toString()));
        // The backend says what it plays once the stream does.
        QTRY_VERIFY_WITH_TIMEOUT(!playing.isEmpty() || !failed.isEmpty(), 10000);
        QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed.first().first().toString()));
        const QVideoFrame sub = frames.more(10);
        QVERIFY2(decodeFailed.isEmpty(),
                 decodeFailed.isEmpty() ? "" : qPrintable(decodeFailed.first().first().toString()));
        QVERIFY(sub.isValid());
        qInfo("sub (%s): %dx%d, 10 frames within %lld ms", qPrintable(playing.first().first().toString()),
              sub.width(), sub.height(), clock.elapsed());

        playing.clear();
        lease->setQuality("main");
        QTRY_VERIFY_WITH_TIMEOUT(!playing.isEmpty(), 5000);
        // The switch lands at main's next keyframe, announced on its own.
        QTRY_VERIFY_WITH_TIMEOUT(playing.last().first().toString() == "main", 12000);
        const QVideoFrame main = frames.resized(sub.size());
        QVERIFY2(main.isValid(), "no frame of the main stream's size came");
        QVERIFY(frames.more(10).isValid());
        qInfo("main: %dx%d", main.width(), main.height());
        QVERIFY(failed.isEmpty());
        decoder.stop();
        lease.reset();
    }

    // Another camera started on a mid replaces its video, and the tile's
    // decoder gets the new camera's frames.
    void anotherCameraOnAMidPlays() {
        const QString other = qEnvironmentVariable("REEFRAME_LIVE_CAMERA2");
        if (other.isEmpty())
            QSKIP("set REEFRAME_LIVE_CAMERA2 to a second camera");
        auto lease = LiveSessions::lease(m_client);
        const QStringList cameras{m_camera, other, m_camera};
        for (const QString& camera : cameras) {
            auto packets = std::make_shared<LivePackets>();
            LiveDecoder decoder;
            Frames frames{decoder};
            decoder.start(packets);
            lease->start({camera, "sub"}, packets);
            const QVideoFrame frame = frames.more(5);
            qInfo("%s: %s", qPrintable(camera), frame.isValid() ? "frames" : "no frames");
            QVERIFY(frame.isValid());
            decoder.stop();
        }
    }

    // Sixteen mids of one session keep the camera's frame rate. It waits for
    // the earlier tests' session to close, since a reused mid still gets the
    // stream it played before for up to two seconds after the new one starts.
    void sixteenMidsKeepTheirFrameRate() {
        QTRY_VERIFY_WITH_TIMEOUT(LiveSessions::of(m_client)->sessions().isEmpty(), 15000);
        auto udp = [] {
            QFile f("/proc/net/snmp");
            f.open(QIODevice::ReadOnly);
            const QList<QByteArray> lines = f.readAll().split('\n');
            for (int i = 0; i + 1 < lines.size(); ++i)
                if (lines[i].startsWith("Udp:") && lines[i + 1].startsWith("Udp:"))
                    return lines[i] + "\n" + lines[i + 1];
            return QByteArray();
        };
        struct Tile {
            std::unique_ptr<LiveLease> lease;
            std::shared_ptr<LivePackets> packets = std::make_shared<LivePackets>();
            std::unique_ptr<LiveDecoder> decoder = std::make_unique<LiveDecoder>();
            int frames = 0;
        };
        std::vector<Tile> tiles(16);
        qInfo("%s", udp().constData());
        for (Tile& tile : tiles) {
            QObject::connect(tile.decoder.get(), &LiveDecoder::frameReady, tile.decoder.get(),
                             [&tile] { tile.decoder->takeFrame(), ++tile.frames; });
            tile.decoder->start(tile.packets);
            tile.lease = LiveSessions::lease(m_client);
            tile.lease->start({m_camera, "sub"}, tile.packets);
        }
        QTest::qWait(2000);
        for (Tile& tile : tiles)
            tile.frames = 0;
        QTest::qWait(4000);
        QStringList rates;
        int slowest = 1000;
        for (const Tile& tile : tiles) {
            rates << QString::number(tile.frames / 4.0);
            slowest = std::min(slowest, tile.frames / 4);
        }
        qInfo("fps per mid: %s", qPrintable(rates.join(' ')));
        qInfo("%s", udp().constData());
        for (Tile& tile : tiles)
            tile.decoder->stop();
        QVERIFY2(slowest >= 20, qPrintable(rates.join(' ')));
    }

    // Nine tiles that start their cameras again together, twice, before the
    // backend answers, as a grid does when its template changes, all play.
    void nineTilesStartedAgainTogetherPlay() {
        struct Tile {
            std::unique_ptr<LiveLease> lease;
            std::shared_ptr<LivePackets> packets;
            std::unique_ptr<LiveDecoder> decoder;
            int frames = 0;
        };
        std::vector<Tile> tiles(9);
        auto startAll = [&] {
            for (Tile& tile : tiles) {
                if (tile.decoder)
                    tile.decoder->stop();
                tile.frames = 0;
                tile.packets = std::make_shared<LivePackets>();
                tile.decoder = std::make_unique<LiveDecoder>();
                QObject::connect(tile.decoder.get(), &LiveDecoder::frameReady, tile.decoder.get(),
                                 [&tile] { tile.decoder->takeFrame(), ++tile.frames; });
                tile.decoder->start(tile.packets);
                if (!tile.lease)
                    tile.lease = LiveSessions::lease(m_client);
                tile.lease->start({m_camera, "sub"}, tile.packets);
            }
        };
        startAll();
        QTest::qWait(300);
        startAll();
        QTest::qWait(50);
        startAll();
        const auto playing = [&] {
            return std::count_if(tiles.begin(), tiles.end(), [](const Tile& t) { return t.frames > 2; });
        };
        QTest::qWaitFor([&] { return playing() == 9; }, 3000);
        QCOMPARE(playing(), 9);
        for (Tile& tile : tiles)
            tile.decoder->stop();
    }

    // Each mid's video reaches its own decoder, by the SSRC the answer names
    // for it, and an unknown camera on one mid leaves the other playing.
    void twoMidsOfOneSessionPlayAtOnce() {
        auto packetsA = std::make_shared<LivePackets>();
        auto packetsB = std::make_shared<LivePackets>();
        LiveDecoder decoderA, decoderB;
        Frames framesA{decoderA}, framesB{decoderB};
        decoderA.start(packetsA);
        decoderB.start(packetsB);
        auto a = LiveSessions::lease(m_client);
        auto b = LiveSessions::lease(m_client);
        QCOMPARE(a->session(), b->session());
        QVERIFY(a->mid() != b->mid());
        QSignalSpy failedA(a.get(), &LiveLease::failed);
        QSignalSpy failedB(b.get(), &LiveLease::failed);
        a->start({m_camera, "sub"}, packetsA);
        b->start({m_camera, "main"}, packetsB);
        QVERIFY(framesA.more(10).isValid());
        QVERIFY(framesB.more(10).isValid());
        QVERIFY2(failedA.isEmpty() && failedB.isEmpty(), "a mid failed");
        qInfo("mid %s: %dx%d, mid %s: %dx%d", qPrintable(a->mid()), framesA.last.width(), framesA.last.height(),
              qPrintable(b->mid()), framesB.last.width(), framesB.last.height());

        auto unknown = LiveSessions::lease(m_client);
        QSignalSpy failedUnknown(unknown.get(), &LiveLease::failed);
        unknown->start({"00000000-0000-0000-0000-000000000000", "sub"}, std::make_shared<LivePackets>());
        QTRY_VERIFY_WITH_TIMEOUT(!failedUnknown.isEmpty(), 10000);
        QCOMPARE(failedUnknown.first().at(2).toBool(), false);
        QVERIFY(framesA.more(10).isValid());
        QVERIFY(a->isAlive());
        decoderA.stop();
        decoderB.stop();
    }
};

QTEST_MAIN(tst_LiveSessionReal)
#include "tst_LiveSessionReal.moc"
