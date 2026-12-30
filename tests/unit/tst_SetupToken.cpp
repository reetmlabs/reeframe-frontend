// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "BackendClient.h"
#include "FakeBackendServer.h"

#include <QSignalSpy>
#include <QtTest>

// A fresh server creates its first user only with the setup token it
// printed when it was installed; a server that has its users signs in as
// before.
class tst_SetupToken : public QObject {
    Q_OBJECT
    FakeBackendServer* m_server = nullptr;

  private slots:
    void init() {
        m_server = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
    }
    void cleanup() { delete m_server; }

    void aServerThatHasItsUsersSignsInWithoutAToken() {
        BackendClient c("n", QUrl(m_server->url()));
        c.signIn("admin", "e2e-password");
        QTRY_VERIFY(c.hasSession());
        QVERIFY(!c.setupTokenNeeded());
    }

    void aWrongPasswordThereDoesNotAskForAToken() {
        BackendClient c("n", QUrl(m_server->url()));
        QSignalSpy failed(&c, &BackendClient::signInFailed);
        c.signIn("admin", "wrong");
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!c.setupTokenNeeded());
    }

    void aFreshServerAsksForItsToken() {
        m_server->setFreshInstall("tok-123");
        BackendClient c("n", QUrl(m_server->url()));
        QSignalSpy failed(&c, &BackendClient::signInFailed);
        c.signIn("owner", "pw");
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(c.setupTokenNeeded());
        QVERIFY(!c.hasSession());

        c.signIn("owner", "pw", "nope");
        QTRY_COMPARE(failed.count(), 2);
        QVERIFY(failed.at(1).at(0).toString().contains("setup token"));
        QVERIFY(!c.hasSession());

        c.signIn("owner", "pw", " tok-123 ");
        QTRY_VERIFY(c.hasSession());
        QVERIFY(!c.setupTokenNeeded());
        QCOMPARE(c.username(), QStringLiteral("owner"));
    }

    void theTokenIsUsedUp() {
        m_server->setFreshInstall("tok-123");
        BackendClient first("n", QUrl(m_server->url()));
        first.signIn("owner", "pw", "tok-123");
        QTRY_VERIFY(first.hasSession());

        // Setup is done: the token makes no second admin; the user signs in.
        BackendClient second("m", QUrl(m_server->url()));
        QSignalSpy failed(&second, &BackendClient::signInFailed);
        second.signIn("intruder", "pw", "tok-123");
        QTRY_COMPARE(failed.count(), 1);
        second.signIn("owner", "pw");
        QTRY_VERIFY(second.hasSession());
    }
};

QTEST_MAIN(tst_SetupToken)
#include "tst_SetupToken.moc"
