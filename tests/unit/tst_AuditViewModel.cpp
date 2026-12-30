// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ApiError.h"
#include "AppDatabase.h"
#include "AuditViewModel.h"
#include "BackendClient.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "SiteManager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

// Drives the Audit view model against the fake backend's activity log, for
// each role, the way the app talks to the real one.
class TestAuditViewModel : public QObject {
    Q_OBJECT

  private:
    // A signed-in site on a fresh fake backend whose user has this role.
    BackendClient* connect(const QString& role, int extraEvents = 0) {
        QJsonArray events;
        auto add = [&events](const QString& id, const QString& user, const QString& action,
                             const QString& label, const QString& result, int ago) {
            events.append(QJsonObject{
                {"id", id}, {"occurred_at", QString("{{now-%1}}").arg(ago)},
                {"user_id", user == "intruder" ? QJsonValue() : QJsonValue("user-" + user)},
                {"user_name", user}, {"user_role", "admin"}, {"action", action},
                {"action_label", label}, {"target_type", "camera"}, {"target_id", "cam-1"},
                {"target_name", id == "e1" ? QJsonValue("Lobby") : QJsonValue()},
                {"result", result}, {"client_addr", "10.0.0.5"},
                {"detail", QJsonObject{{"fields", QJsonArray{"name", "enabled"}}}}});
        };
        add("e1", "admin", "camera.update", "Camera changed", "success", 60);
        add("e2", "intruder", "auth.sign_in", "Signed in", "failed", 120);
        add("e3", "op", "settings.update", "Settings changed", "denied", 180);
        for (int i = 0; i < extraEvents; ++i)
            add(QString("x%1").arg(i), "op", "recording.start", "Recording started", "success", 300 + i);
        const QJsonObject scenario{
            {"user", QJsonObject{{"username", "u"}, {"password", "pw"}, {"role", role}}},
            {"health", QJsonObject{{"version", "test"}}},
            {"audit", QJsonObject{
                {"settings", QJsonObject{{"retention_days", 90}, {"max_retention_days", 90}}},
                {"actions", QJsonArray{
                    QJsonObject{{"name", "auth.sign_in"}, {"label", "Signed in"}, {"target_type", "user"}},
                    QJsonObject{{"name", "camera.update"}, {"label", "Camera changed"}, {"target_type", "camera"}}}},
                {"events", events}}}};
        const QString path = m_dir.filePath(role + QString::number(++m_servers) + ".json");
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write(QJsonDocument(scenario).toJson());
        f.close();
        auto* server = new FakeBackendServer(path, 0, this);
        m_serverUrl = server->url();
        const QString siteId = m_sites->addSite(role);
        m_sites->addNode(siteId, server->url());
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(siteId));
        BackendClient* client = m_sites->clientForSite(siteId);
        QSignalSpy perms(client, &BackendClient::permissionsChanged);
        client->signIn("u", "pw");
        if (!client->permissionsKnown())
            perms.wait(5000);
        return client;
    }

    void waitLoaded() {
        QTRY_VERIFY_WITH_TIMEOUT(!m_vm->loading(), 5000);
    }

    QStringList column(int role) const {
        QStringList out;
        for (int r = 0; r < m_vm->events()->rowCount(); ++r)
            out << m_vm->events()->index(r, 0).data(role).toString();
        return out;
    }

    QTemporaryDir m_dir;
    int m_servers = 0;
    QString m_serverUrl;

    // The body of the last request the fake backend saw for this path.
    QJsonObject lastBody(const QString& path) {
        QNetworkAccessManager nam;
        QNetworkReply* reply = nam.get(QNetworkRequest(QUrl(m_serverUrl + "/__fake/requests")));
        QSignalSpy done(reply, &QNetworkReply::finished);
        done.wait(5000);
        QJsonObject body;
        for (const QJsonValue& r : QJsonDocument::fromJson(reply->readAll()).array())
            if (r["path"].toString() == path)
                body = r["body"].toObject();
        reply->deleteLater();
        return body;
    }
    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;
    AuditViewModel* m_vm = nullptr;

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Audit Tests"));
        m_db = new AppDatabase(this);
        m_coordinators = new CoordinatorManager(m_db, this);
        m_sites = new SiteManager(m_db, m_coordinators, this);
    }

    void init() { m_vm = new AuditViewModel(m_sites, this); }
    void cleanup() { delete m_vm; }

    void proErrorIsReadFromTheBody() {
        const ApiError e = ApiError::fromJson(
            403, R"({"code":"pro_required","message":"Exports need Pro.","feature":"audit.export"})");
        QVERIFY(e.isProRequired());
        QCOMPARE(e.text(), QStringLiteral("Exports need Pro."));
        QCOMPARE(e.feature, QStringLiteral("audit.export"));
        const ApiError f = ApiError::fromJson(
            403, R"({"error":"no","code":"forbidden","permission":"settings.write"})");
        QVERIFY(f.isForbidden());
        QVERIFY(f.text().contains("settings.write"));
    }

    void pathCarriesTheFilters() {
        m_vm->setRange("all");
        m_vm->setQuery("a+b c");
        m_vm->setResultFilter("failed");
        const QString path = m_vm->eventsPath("10", QDateTime::currentDateTimeUtc());
        QVERIFY(path.startsWith("/audit/events?"));
        QVERIFY(path.contains("q=a%2Bb%20c"));
        QVERIFY(path.contains("result=failed"));
        QVERIFY(path.contains("cursor=10"));
        QVERIFY(path.contains("limit=100"));
        QVERIFY(!path.contains("from="));
        m_vm->setRange("24h");
        QVERIFY(m_vm->eventsPath({}, QDateTime::currentDateTimeUtc()).contains("from="));
    }

    void adminSeesTheLogAndItsLabels() {
        BackendClient* client = connect("admin");
        QVERIFY(client->permissionsKnown());
        QVERIFY(client->allows("audit.read"));
        QVERIFY(m_vm->canRead());
        QVERIFY(m_vm->canChangeSettings());

        m_vm->activate();
        waitLoaded();
        // The three entries plus this sign-in, newest first.
        QCOMPARE(m_vm->events()->rowCount(), 4);
        QCOMPARE(column(AuditEventModel::ActionTextRole).first(), QStringLiteral("Signed in"));
        QVERIFY(column(AuditEventModel::UserTextRole).contains("intruder"));
        QTRY_COMPARE(m_vm->actions().size(), 3);
        QTRY_COMPARE(m_vm->retentionDays(), 90);
        QCOMPARE(m_vm->maxRetentionDays(), 90);

        m_vm->setSelectedRow(1);
        QCOMPARE(m_vm->selectedTitle(), QStringLiteral("Camera changed"));
        bool sawFields = false;
        for (const QVariant& row : m_vm->selectedDetails())
            sawFields |= row.toMap().value("value").toString() == "name, enabled";
        QVERIFY(sawFields);
        QCOMPARE(column(AuditEventModel::TargetTextRole).at(1), QStringLiteral("Lobby"));
        QCOMPARE(column(AuditEventModel::TargetTextRole).at(2), QStringLiteral("camera cam-1"));
    }

    void filtersNarrowTheLog() {
        connect("admin");
        m_vm->activate();
        waitLoaded();
        m_vm->setResultFilter("failed");
        waitLoaded();
        QCOMPARE(column(AuditEventModel::ResultTextRole), QStringList{"Failed"});
        QCOMPARE(column(AuditEventModel::ResultStateRole), QStringList{"danger"});

        m_vm->setResultFilter("");
        m_vm->setQuery("SETTINGS");
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->events()->rowCount(), 1, 3000);
        waitLoaded();
        QCOMPARE(column(AuditEventModel::ResultTextRole), QStringList{"Denied"});

        m_vm->setQuery("");
        m_vm->setActionFilter("camera.update");
        waitLoaded();
        QCOMPARE(m_vm->events()->rowCount(), 1);

        m_vm->setActionFilter("recording.start");
        waitLoaded();
        QCOMPARE(m_vm->events()->rowCount(), 0);
        QCOMPARE(m_vm->emptyText(), QStringLiteral("Nothing matches these filters."));
    }

    void pagesFollowTheCursor() {
        connect("admin", 150);
        m_vm->activate();
        waitLoaded();
        QCOMPARE(m_vm->events()->rowCount(), AuditViewModel::kPageSize);
        QVERIFY(m_vm->hasMore());
        m_vm->loadMore();
        waitLoaded();
        QCOMPARE(m_vm->events()->rowCount(), 154);
        QVERIFY(!m_vm->hasMore());
    }

    void retentionUpToTheLimitThenProRequired() {
        connect("admin");
        m_vm->activate();
        waitLoaded();
        QSignalSpy toast(m_vm, &AuditViewModel::toast);
        m_vm->setRetentionDays(30);
        QTRY_COMPARE(m_vm->retentionDays(), 30);
        QCOMPARE(toast.count(), 1);

        m_vm->setRetentionDays(365);
        QTRY_VERIFY(!m_vm->noticeText().isEmpty());
        QVERIFY(m_vm->noticePro());
        QCOMPARE(m_vm->noticeSource(), QStringLiteral("retention"));
        QVERIFY(m_vm->noticeText().contains("90 days"));
        QCOMPARE(m_vm->retentionDays(), 30);
        // The backend sent no Learn more link, so there is none.
        QVERIFY(!m_vm->canLearnMore());
        QVERIFY(m_vm->learnMoreUrl().isEmpty());
        m_vm->dismissNotice();
        QVERIFY(m_vm->noticeText().isEmpty());
    }

    void proActionsShowTheServerMessageWhereClicked() {
        connect("admin");
        m_vm->activate();
        waitLoaded();
        m_vm->setResultFilter(QStringLiteral("failed"));
        m_vm->exportLog();
        QTRY_COMPARE(m_vm->noticeSource(), QStringLiteral("toolbar"));
        const QJsonObject body = lastBody("/audit/export");
        QCOMPARE(body["format"].toString(), QStringLiteral("csv"));
        QCOMPARE(body["result"].toString(), QStringLiteral("failed"));
        QVERIFY(body.contains("from"));
        QVERIFY(m_vm->noticePro());
        QCOMPARE(m_vm->noticeText(), QStringLiteral("Exporting the activity log needs Reeframe Pro."));
        m_vm->openReports();
        QTRY_COMPARE(m_vm->noticeSource(), QStringLiteral("reports"));
        m_vm->requestRedaction();
        QTRY_COMPARE(m_vm->noticeSource(), QStringLiteral("redaction"));
    }

    void auditorReadsButCannotChangeSettings() {
        connect("auditor");
        QVERIFY(m_vm->canRead());
        QVERIFY(!m_vm->canChangeSettings());
        QVERIFY(!m_vm->settingsDisabledReason().isEmpty());
        m_vm->activate();
        waitLoaded();
        QVERIFY(m_vm->events()->rowCount() > 0);
        m_vm->setRetentionDays(30);
        QTRY_VERIFY(!m_vm->noticeText().isEmpty());
        QVERIFY(!m_vm->noticePro());
        QVERIFY(m_vm->noticeText().contains("settings.write"));
    }

    void viewerHasNoActivityLog() {
        connect("viewer");
        QVERIFY(!m_vm->canRead());
        m_vm->activate();
        waitLoaded();
        QCOMPARE(m_vm->events()->rowCount(), 0);
        QCOMPARE(m_vm->emptyText(), QStringLiteral("Your role does not include the activity log."));
    }

    void signOutIsSentToTheServer() {
        BackendClient* client = connect("admin");
        client->logout();
        QVERIFY(!client->hasSession());
        QVERIFY(!client->permissionsKnown());
        QSignalSpy perms(client, &BackendClient::permissionsChanged);
        client->signIn("u", "pw");
        QVERIFY(perms.wait(5000));
        m_vm->activate();
        waitLoaded();
        QTRY_VERIFY(column(AuditEventModel::ActionTextRole).contains("Signed out"));
    }
};

QTEST_MAIN(TestAuditViewModel)
#include "tst_AuditViewModel.moc"
