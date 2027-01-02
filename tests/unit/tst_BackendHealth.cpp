// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "BackendClient.h"

#include <QRestReply>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

// A backend whose connection goes dead without closing, as after a network
// move, is given up after two health checks without a reply: requests waiting
// on it fail instead of waiting forever, and later ones get through.
class tst_BackendHealth : public QObject {
    Q_OBJECT

  private slots:
    void requestsOnADeadConnectionFailAndLaterOnesGetThrough() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        // Until answering, the server reads requests and never replies.
        bool answering = false;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            while (QTcpSocket* s = server.nextPendingConnection()) {
                s->setParent(&server);
                connect(s, &QTcpSocket::readyRead, s, [&answering, s] {
                    s->readAll();
                    if (answering)
                        s->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                                 "Content-Length: 2\r\n\r\n{}");
                });
            }
        });

        BackendClient client("n", QUrl(QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort())));
        bool waitedDone = false;
        QNetworkReply::NetworkError waitedError = QNetworkReply::NoError;
        client.get("/cameras", this, [&](QRestReply& reply) {
            waitedDone = true;
            waitedError = reply.error();
        });

        client.pollHealthForTest();
        QTRY_COMPARE_WITH_TIMEOUT(client.status(), BackendClient::Status::Error, 5000);
        QVERIFY(!waitedDone);
        client.pollHealthForTest();
        QTRY_VERIFY_WITH_TIMEOUT(waitedDone, 10000);
        QCOMPARE(waitedError, QNetworkReply::OperationCanceledError);

        answering = true;
        client.pollHealthForTest();
        QTRY_COMPARE_WITH_TIMEOUT(client.status(), BackendClient::Status::Online, 10000);
        bool laterOk = false;
        client.get("/cameras", this, [&](QRestReply& reply) { laterOk = reply.isSuccess(); });
        QTRY_VERIFY_WITH_TIMEOUT(laterOk, 5000);
    }
};

QTEST_MAIN(tst_BackendHealth)
#include "tst_BackendHealth.moc"
