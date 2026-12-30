// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "CoordinatorManager.h"
#include "SecretStore.h"
#include "SiteManager.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QtTest>

namespace {
// A keychain in memory: it answers at once, and can be out of reach or
// refuse writes.
class MemoryKeychain : public SecretBackend {
  public:
    using SecretBackend::SecretBackend;
    bool reachable = true;
    bool acceptsWrites = true;
    bool found = false;
    QByteArray data;
    void read(std::function<void(Result, const QByteArray&)> done) override {
        done(!reachable ? Result::Unavailable : found ? Result::Ok : Result::Missing, data);
    }
    void write(const QByteArray& d, std::function<void(bool)> done) override {
        if (acceptsWrites) {
            data = d;
            found = true;
        }
        done(acceptsWrites);
    }
    QString stored(const QString& key) const {
        return QJsonDocument::fromJson(data).object().value(key).toString();
    }
};
} // namespace

// Sign-in tokens: in the keychain when it answers, otherwise in the app
// database, which only its owner reads; tokens an earlier version kept as
// preferences move over.
class tst_SecretStore : public QObject {
    Q_OBJECT
    AppDatabase* m_db = nullptr;

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Secret Store Tests"));
    }
    void init() {
        m_db = new AppDatabase(this);
        m_db->secrets()->removePrefix(QString());
    }
    void cleanup() {
        delete m_db;
        m_db = nullptr;
    }

    void theDatabaseIsForItsOwnerOnly() {
        const QString file =
            QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/app.db";
        QCOMPARE(QFile::permissions(file) & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup
                                             | QFile::WriteOther),
                 QFileDevice::Permissions());
    }

    void withoutAKeychainTheDatabaseKeepsThem() {
        m_db->secrets()->setValue("a", "1");
        QCOMPARE(m_db->loadSecrets().value("a"), QStringLiteral("1"));
        m_db->secrets()->setValue("a", {});
        QVERIFY(m_db->loadSecrets().isEmpty());
    }

    void reachingTheKeychainMovesThemThere() {
        m_db->secrets()->setValue("a", "1");
        MemoryKeychain keychain;
        keychain.found = true;
        keychain.data = R"({"a":"old","b":"2"})";
        m_db->secrets()->useKeychain(&keychain);
        QVERIFY(m_db->secrets()->inKeychain());
        // The database's value was written later, so it wins.
        QCOMPARE(m_db->secrets()->value("a"), QStringLiteral("1"));
        QCOMPARE(m_db->secrets()->value("b"), QStringLiteral("2"));
        QCOMPARE(keychain.stored("a"), QStringLiteral("1"));
        QVERIFY(m_db->loadSecrets().isEmpty());
        m_db->secrets()->setValue("c", "3");
        QCOMPARE(keychain.stored("c"), QStringLiteral("3"));
        QVERIFY(m_db->loadSecrets().isEmpty());
    }

    void anUnreachableKeychainLeavesThemInTheDatabase() {
        m_db->secrets()->setValue("a", "1");
        MemoryKeychain keychain;
        keychain.reachable = false;
        m_db->secrets()->useKeychain(&keychain);
        QVERIFY(!m_db->secrets()->inKeychain());
        QCOMPARE(m_db->loadSecrets().value("a"), QStringLiteral("1"));
    }

    void aRefusedWriteFallsBackToTheDatabase() {
        MemoryKeychain keychain;
        m_db->secrets()->useKeychain(&keychain);
        QVERIFY(m_db->secrets()->inKeychain());
        keychain.acceptsWrites = false;
        m_db->secrets()->setValue("a", "1");
        QVERIFY(!m_db->secrets()->inKeychain());
        QCOMPARE(m_db->loadSecrets().value("a"), QStringLiteral("1"));
    }

    void severalKeysGoInOneWrite() {
        m_db->secrets()->setValues({{"a", "1"}, {"b", "2"}});
        QCOMPARE(m_db->loadSecrets().value("a"), QStringLiteral("1"));
        QCOMPARE(m_db->loadSecrets().value("b"), QStringLiteral("2"));
        m_db->secrets()->setValues({{"a", "3"}, {"b", {}}});
        QCOMPARE(m_db->loadSecrets().value("a"), QStringLiteral("3"));
        QVERIFY(!m_db->loadSecrets().contains("b"));

        MemoryKeychain keychain;
        m_db->secrets()->useKeychain(&keychain);
        QSignalSpy written(m_db->secrets(), &SecretStore::written);
        m_db->secrets()->setValues({{"a", "4"}, {"b", "5"}});
        QCOMPARE(written.count(), 1);
        QCOMPARE(keychain.stored("a"), QStringLiteral("4"));
        QCOMPARE(keychain.stored("b"), QStringLiteral("5"));
    }

    void siteTokensKeptAsPreferencesMoveToTheStore() {
        CoordinatorManager coordinators(m_db);
        QString node;
        QString site;
        {
            SiteManager sites(m_db, &coordinators);
            site = sites.addSite("Secret site");
            sites.addNode(site, "http://127.0.0.1:9");
            node = sites.clientForSite(site)->nodeId();
        }
        // An earlier version kept the tokens as preferences.
        m_db->setPreference("auth." + node + ".access_token", "acc");
        m_db->setPreference("auth." + node + ".refresh_token", "ref");
        m_db->setPreference("auth." + node + ".username", "admin");
        SiteManager reopened(m_db, &coordinators);
        QCOMPARE(reopened.clientForSite(site)->accessToken(), QStringLiteral("acc"));
        QCOMPARE(m_db->secrets()->value("auth." + node + ".access_token"), QStringLiteral("acc"));
        QCOMPARE(m_db->secrets()->value("auth." + node + ".refresh_token"), QStringLiteral("ref"));
        QVERIFY(m_db->preference("auth." + node + ".access_token").isEmpty());
        QVERIFY(m_db->preference("auth." + node + ".refresh_token").isEmpty());
        QCOMPARE(m_db->preference("auth." + node + ".username"), QStringLiteral("admin"));
        // Removing the site takes its tokens.
        reopened.removeSite(site);
        QVERIFY(m_db->secrets()->value("auth." + node + ".access_token").isEmpty());
    }

    void coordinatorTokensKeptInItsPreferenceMoveToTheStore() {
        m_db->setPreference("coordinator.deployment",
                            R"({"endpoints":["https://c.example"],"username":"u",)"
                            R"("access_token":"acc","refresh_token":"ref"})");
        CoordinatorManager coordinators(m_db);
        QCOMPARE(coordinators.accessToken(), QStringLiteral("acc"));
        QCOMPARE(m_db->secrets()->value("coordinator.access_token"), QStringLiteral("acc"));
        const QString pref = m_db->preference("coordinator.deployment");
        QVERIFY2(!pref.contains("acc") && !pref.contains("ref"), qPrintable(pref));
        QVERIFY(pref.contains("c.example"));
        m_db->setPreference("coordinator.deployment", {});
        m_db->secrets()->removePrefix("coordinator.");
    }
};

QTEST_GUILESS_MAIN(tst_SecretStore)
#include "tst_SecretStore.moc"
