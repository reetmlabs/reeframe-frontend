// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "BackendClient.h"
#include "FakeBackendServer.h"
#include "LiveDecoder.h"
#include "PinnedTlsTunnel.h"
#include "RestreamAuth.h"

#include <QSignalSpy>
#include <QTcpSocket>
#include <QtTest>

// rtsps restreams play through a local tunnel that holds the server to the
// pinned certificate: nothing passes until the server has shown it.
class tst_PinnedTlsTunnel : public QObject {
    Q_OBJECT
    FakeTlsServer* m_server = nullptr;
    QByteArray m_received;

  private slots:
    void init() {
        m_received.clear();
        m_server = new FakeTlsServer(this);
        m_server->tls = 1;
        connect(m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = m_server->nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, s, [this, s] {
                    const QByteArray data = s->readAll();
                    m_received += data;
                    s->write("pong:" + data);
                });
            }
        });
        QVERIFY(m_server->listen(QHostAddress::LocalHost, 0));
    }
    void cleanup() { delete m_server; }

    void bytesPassBothWaysForThePinnedCertificate() {
        PinnedTlsTunnel tunnel("127.0.0.1", m_server->serverPort(), FakeBackendServer::fingerprint());
        QVERIFY(tunnel.localPort() != 0);
        QTcpSocket local;
        local.connectToHost(QHostAddress::LocalHost, tunnel.localPort());
        QVERIFY(local.waitForConnected(3000));
        // Sent before the handshake is done: held until the server is trusted.
        local.write("ping");
        QTRY_VERIFY(local.bytesAvailable() >= 9);
        QCOMPARE(local.readAll(), QByteArray("pong:ping"));
        QVERIFY(!tunnel.refused());
        QCOMPARE(tunnel.seenFingerprint(), FakeBackendServer::fingerprint());
    }

    void anotherCertificateGetsNothing() {
        PinnedTlsTunnel tunnel("127.0.0.1", m_server->serverPort(),
                               FakeBackendServer::otherFingerprint());
        QTcpSocket local;
        local.connectToHost(QHostAddress::LocalHost, tunnel.localPort());
        QVERIFY(local.waitForConnected(3000));
        local.write("DESCRIBE secret");
        QTRY_COMPARE(local.state(), QAbstractSocket::UnconnectedState);
        QVERIFY(tunnel.refused());
        QCOMPARE(tunnel.seenFingerprint(), FakeBackendServer::fingerprint());
        QCOMPARE(m_received, QByteArray());
    }

    void onlyOneLocalConnectionIsTaken() {
        PinnedTlsTunnel tunnel("127.0.0.1", m_server->serverPort(), FakeBackendServer::fingerprint());
        QTcpSocket first;
        first.connectToHost(QHostAddress::LocalHost, tunnel.localPort());
        QVERIFY(first.waitForConnected(3000));
        first.write("a");
        QTRY_VERIFY(first.bytesAvailable() > 0);
        QTcpSocket second;
        second.connectToHost(QHostAddress::LocalHost, tunnel.localPort());
        QVERIFY(!second.waitForConnected(1000) || !second.waitForReadyRead(500));
    }

    void anRtspsRestreamWithoutAKnownCertificateIsNotPlayed() {
        LiveDecoder decoder;
        QSignalSpy failed(&decoder, &LiveDecoder::failed);
        decoder.start(QUrl("rtsps://127.0.0.1:1/cam/sub"));
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(failed.at(0).at(0).toString().contains("certificate isn't known"));
    }

    void anRtspsRestreamWithAnotherCertificateIsNotPlayed() {
        LiveDecoder decoder;
        QSignalSpy failed(&decoder, &LiveDecoder::failed);
        decoder.start(QUrl(QString("rtsps://127.0.0.1:%1/cam/sub").arg(m_server->serverPort())),
                      "restream", "pw", FakeBackendServer::otherFingerprint());
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 15000);
        QVERIFY(failed.at(0).at(0).toString().contains("another certificate"));
        QCOMPARE(m_received, QByteArray());
    }

    void theDecodersRtspRequestsReachTheTrustedServer() {
        LiveDecoder decoder;
        decoder.start(QUrl(QString("rtsps://127.0.0.1:%1/cam/sub").arg(m_server->serverPort())),
                      "restream", "pw", FakeBackendServer::fingerprint());
        QTRY_VERIFY_WITH_TIMEOUT(m_received.contains("RTSP/1.0"), 10000);
        QVERIFY(m_received.contains("/cam/sub"));
        decoder.stop();
    }

    void theSitesPinWinsOverTheAnnouncedOne() {
        QCOMPARE(RestreamAuth::fingerprintFor("AA", "BB"), QStringLiteral("AA"));
        QCOMPARE(RestreamAuth::fingerprintFor("", "BB"), QStringLiteral("BB"));

        BackendClient client("n", QUrl("https://10.9.0.1:8080"));
        RestreamAuth::bind("rtsps://10.9.0.1:322/cam/sub", &client, "BB");
        QCOMPARE(RestreamAuth::loginFor("rtsps://10.9.0.1:322/cam/main").fingerprint, QStringLiteral("BB"));
        client.setPinnedFingerprint("AA");
        QCOMPARE(RestreamAuth::loginFor("rtsps://10.9.0.1:322/cam/main").fingerprint, QStringLiteral("AA"));
        // Plain RTSP has no certificate.
        RestreamAuth::bind("rtsp://10.9.0.1:8554/cam/sub", &client, "BB");
        QCOMPARE(RestreamAuth::loginFor("rtsp://10.9.0.1:8554/cam/sub").fingerprint, QString());
    }
};

QTEST_MAIN(tst_PinnedTlsTunnel)
#include "tst_PinnedTlsTunnel.moc"
