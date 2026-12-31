// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "BackendClient.h"
#include "LiveDecoder.h"
#include "LivePackets.h"
#include "LiveSession.h"

#include <QSignalSpy>
#include <rtc/rtc.hpp>
#include <QtTest>

// Plays a camera over a live session of a real backend (0.4.2 or later) into
// the decoder, then switches it to its other stream. Skipped unless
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

        LiveSession session;
        QSignalSpy connected(&session, &LiveSession::connected);
        QSignalSpy playing(&session, &LiveSession::playing);
        QSignalSpy failed(&session, &LiveSession::failed);
        QElapsedTimer clock;
        clock.start();
        session.start(m_client, {m_camera, "sub"}, packets);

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
        session.setQuality("main");
        QTRY_VERIFY_WITH_TIMEOUT(!playing.isEmpty(), 5000);
        // The switch lands at main's next keyframe, announced on its own.
        QTRY_VERIFY_WITH_TIMEOUT(playing.last().first().toString() == "main", 12000);
        const QVideoFrame main = frames.resized(sub.size());
        QVERIFY2(main.isValid(), "no frame of the main stream's size came");
        QVERIFY(frames.more(10).isValid());
        qInfo("main: %dx%d", main.width(), main.height());
        QVERIFY(failed.isEmpty());
        session.stop();
        decoder.stop();
    }

    void anUnknownCameraFails() {
        LiveSession session;
        QSignalSpy failed(&session, &LiveSession::failed);
        session.start(m_client, {"00000000-0000-0000-0000-000000000000", "sub"},
                      std::make_shared<LivePackets>());
        QTRY_VERIFY_WITH_TIMEOUT(!failed.isEmpty(), 10000);
        QCOMPARE(failed.first().at(1).toBool(), false);
    }
};

QTEST_MAIN(tst_LiveSessionReal)
#include "tst_LiveSessionReal.moc"
