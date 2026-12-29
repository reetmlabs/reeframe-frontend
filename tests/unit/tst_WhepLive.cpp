// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "BackendClient.h"
#include "LiveDecoder.h"
#include "LivePackets.h"
#include "WhepSession.h"

#include <QSignalSpy>
#include <QtTest>

// Plays real streams over WebRTC from a WHEP server, such as `reeflow serve`
// with an `api` section, into the decoder. Skipped unless
// REEFRAME_WHEP_BASE names the server (http://127.0.0.1:1984) and
// REEFRAME_WHEP_STREAMS its streams, comma separated (cam1,cam2).
class tst_WhepLive : public QObject {
    Q_OBJECT

  private slots:
    void streamsPlay_data() {
        QTest::addColumn<QString>("stream");
        const QStringList streams = qEnvironmentVariable("REEFRAME_WHEP_STREAMS").split(',', Qt::SkipEmptyParts);
        for (const QString& s : streams)
            QTest::newRow(qPrintable(s)) << s;
        if (streams.isEmpty())
            QTest::newRow("none") << QString();
    }

    void streamsPlay() {
        QFETCH(QString, stream);
        const QString base = qEnvironmentVariable("REEFRAME_WHEP_BASE");
        if (base.isEmpty() || stream.isEmpty())
            QSKIP("set REEFRAME_WHEP_BASE and REEFRAME_WHEP_STREAMS to play from a WHEP server");

        BackendClient client("live", QUrl(base));
        client.setRequiresPin(false);
        auto packets = std::make_shared<LivePackets>();
        LiveDecoder decoder;
        QSignalSpy opened(&decoder, &LiveDecoder::opened);
        QSignalSpy decodeFailed(&decoder, &LiveDecoder::failed);
        decoder.start(packets);

        WhepSession session;
        QSignalSpy connected(&session, &WhepSession::connected);
        QSignalSpy failed(&session, &WhepSession::failed);
        QElapsedTimer clock;
        clock.start();
        session.start(&client, QStringLiteral("/whep/") + stream, packets);

        QTRY_VERIFY_WITH_TIMEOUT(connected.count() == 1 || failed.count() > 0, 10000);
        QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed.first().first().toString()));
        // frameReady comes once per frame taken.
        QVideoFrame frame;
        int taken = 0;
        connect(&decoder, &LiveDecoder::frameReady, this, [&] {
            frame = decoder.takeFrame();
            ++taken;
        });
        QTRY_VERIFY_WITH_TIMEOUT(taken >= 10 || !decodeFailed.isEmpty(), 10000);
        QVERIFY2(decodeFailed.isEmpty(),
                 decodeFailed.isEmpty() ? "" : qPrintable(decodeFailed.first().first().toString()));
        QVERIFY(frame.isValid());
        qInfo("%s: %dx%d, %s decode, 10 frames within %lld ms", qPrintable(stream),
              frame.width(), frame.height(), opened.first().first().toBool() ? "hardware" : "software",
              clock.elapsed());
        QVERIFY(frame.width() > 0 && frame.height() > 0);
        session.stop();
        decoder.stop();
    }
};

QTEST_MAIN(tst_WhepLive)
#include "tst_WhepLive.moc"
