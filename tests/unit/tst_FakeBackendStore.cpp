// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "../cpp/FakeBackendStore.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

// The fake backend's routes for health, logs, roles, PTZ and events answer
// the shapes and refusals of the backend's API spec.
class TestFakeBackendStore : public QObject {
    Q_OBJECT

  private:
    QTemporaryDir m_dir;
    FakeBackendStore m_store;
    QByteArray m_auth;

    void start(const QString& role) {
        const QString path = QFINDTESTDATA("../e2e/scenario.json");
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        QJsonObject user = root["user"].toObject();
        user["role"] = role;
        root["user"] = user;
        const QString copy = m_dir.filePath(role + ".json");
        QFile out(copy);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(QJsonDocument(root).toJson());
        out.close();
        m_store = FakeBackendStore();
        QString error;
        QVERIFY2(m_store.load(copy, &error), qPrintable(error));
        const QJsonObject login{{"username", user["username"]}, {"password", user["password"]}};
        const auto r = m_store.handle("POST", "/auth/login", QJsonDocument(login).toJson(), {});
        QCOMPARE(r.status, 200);
        m_auth = "Bearer " + QJsonDocument::fromJson(r.body)["access_token"].toString().toUtf8();
    }

    QJsonDocument call(const QByteArray& method, const QByteArray& target, int status,
                       const QJsonObject& body = {}) {
        const auto r = m_store.handle(method, target,
                                      body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson(),
                                      m_auth);
        if (r.status != status)
            qWarning() << method << target << r.status << r.body;
        [&] { QCOMPARE(r.status, status); }();
        return QJsonDocument::fromJson(r.body);
    }

  private slots:
    void permissionsFollowTheRoleTable() {
        start("operator");
        const QJsonArray p = call("GET", "/auth/me", 200)["permissions"].toArray();
        QVERIFY(p.contains("health.read"));
        QVERIFY(p.contains("ptz.control"));
        QVERIFY(!p.contains("audit.read"));
        start("auditor");
        const QJsonArray a = call("GET", "/auth/me", 200)["permissions"].toArray();
        QVERIFY(a.contains("health.read"));
        QVERIFY(!a.contains("ptz.control"));
    }

    void systemHealthAndLogs() {
        start("operator");
        const QJsonObject h = call("GET", "/system/health", 200).object();
        QCOMPARE(h["status"].toString(), QStringLiteral("ok"));
        QVERIFY(h["database"]["ok"].toBool());
        QVERIFY(h["storage"]["total_bytes"].toDouble() > 0);
        QCOMPARE(h["cameras"].toArray().size(), 2);
        QCOMPARE(call("GET", "/system/logs", 200)["lines"].toArray().size(), 2);
        QCOMPARE(call("GET", "/system/logs?level=debug", 200)["lines"].toArray().size(), 3);
        const QJsonArray newer = call("GET", "/system/logs?after=2", 200)["lines"].toArray();
        QCOMPARE(newer.size(), 1);
        QCOMPARE(newer.at(0)["seq"].toInt(), 3);
        call("GET", "/system/logs?limit=0", 400);
        start("viewer");
        QCOMPARE(call("GET", "/system/health", 403)["permission"].toString(),
                 QStringLiteral("health.read"));
    }

    void customRolesAreProOnly() {
        start("admin");
        QCOMPARE(call("GET", "/roles", 200).array().size(), 4);
        const QJsonObject refused = call("POST", "/roles", 403,
                                         {{"name", "Night shift"}, {"permissions", QJsonArray{}}})
                                        .object();
        QCOMPARE(refused["code"].toString(), QStringLiteral("pro_required"));
        QCOMPARE(refused["feature"].toString(), QStringLiteral("roles.custom"));
        start("auditor");
        call("GET", "/roles/viewer", 200);
        QCOMPARE(call("POST", "/roles", 403, {{"name", "x"}})["code"].toString(),
                 QStringLiteral("forbidden"));
    }

    void ptzNeedsItsPermission() {
        start("operator");
        call("POST", "/cameras/cam-front/ptz", 501, {{"mode", "preset"}, {"preset_id", 1}});
        start("auditor");
        call("POST", "/cameras/cam-front/ptz", 403, {{"mode", "preset"}, {"preset_id", 1}});
    }

    void recordingsAndEventsFollowTheRange() {
        start("viewer");
        const auto since = [](int secondsAgo) {
            return QUrl::toPercentEncoding(
                QDateTime::currentDateTimeUtc().addSecs(-secondsAgo).toString(Qt::ISODate));
        };
        const QByteArray range = "?from=" + since(2500) + "&to=" + since(1000);
        // rec-yard-2 ends inside the range and rec-yard-3 is still going.
        const QJsonArray chunks = call("GET", "/cameras/cam-yard/recordings" + range, 200).array();
        QCOMPARE(chunks.size(), 2);
        QCOMPARE(chunks.at(0)["id"].toString(), QStringLiteral("rec-yard-2"));
        QVERIFY(chunks.at(1)["end_time"].isNull());
        const QJsonArray events = call("GET", "/cameras/cam-yard/events" + range, 200).array();
        QCOMPARE(events.size(), 2);
        QCOMPARE(events.at(0)["event_type"].toString(), QStringLiteral("signal_lost"));
        QCOMPARE(call("GET", "/cameras/cam-yard/events", 200).array().size(), 9);
    }

    void eventsInboxFollowsCamerasRangeAndPages() {
        start("operator");
        auto since = [](int secondsAgo) {
            return QUrl::toPercentEncoding(
                QDateTime::currentDateTimeUtc().addSecs(-secondsAgo).toString(Qt::ISODate));
        };
        const QByteArray range = "&from=" + since(2500) + "&to=" + since(1000);
        const QJsonArray ranged = call("GET", "/events?camera_id=cam-yard" + range, 200)["events"].toArray();
        QCOMPARE(ranged.size(), 2);
        QCOMPARE(ranged.at(0)["camera_id"].toString(), QStringLiteral("cam-yard"));
        const QJsonObject first = call("GET", "/events?camera_id=cam-yard&limit=4", 200).object();
        QCOMPARE(first["events"].toArray().size(), 4);
        const QString cursor = first["next_cursor"].toString();
        QVERIFY(!cursor.isEmpty());
        const QJsonObject last =
            call("GET", "/events?camera_id=cam-yard&limit=8&cursor=" + cursor.toUtf8(), 200).object();
        QCOMPARE(last["events"].toArray().size(), 5);
        QVERIFY(last["next_cursor"].isNull());
    }

    void coordinatorMarksSitesPastTheLimitAndRefusesAThird() {
        start("admin");
        const QJsonArray sites = call("GET", "/me/sites", 200).array();
        QCOMPARE(sites.size(), 3);
        QCOMPARE(sites.at(0)["pro_required"].toBool(), false);
        QCOMPARE(sites.at(1)["pro_required"].toBool(), false);
        QCOMPARE(sites.at(2)["name"].toString(), QStringLiteral("Warehouse site"));
        QCOMPARE(sites.at(2)["pro_required"].toBool(), true);

        call("POST", "/me/sites/site-hq/token", 200);
        QCOMPARE(call("POST", "/me/sites/site-warehouse/token", 403)["code"].toString(),
                 QStringLiteral("pro_required"));

        const QJsonObject refused =
            call("POST", "/sites", 403,
                 QJsonObject{{"name", "Yard"}, {"be_url", "https://yard.example"}}).object();
        QCOMPARE(refused["code"].toString(), QStringLiteral("pro_required"));
        QCOMPARE(refused["feature"].toString(), QStringLiteral("multi_site"));
        QCOMPARE(refused["message"].toString(), QStringLiteral("Community supports up to 2 sites"));
        QCOMPARE(refused["learn_more_url"].toString(), QStringLiteral("https://pro.example.test/sites"));
        // Refusals from a server without a configured link carry none.
        QVERIFY(!call("POST", "/me/sites/site-warehouse/token", 403).object()
                     .contains("learn_more_url"));
        call("POST", "/sites", 400, QJsonObject{{"name", "Yard"}, {"be_url", " "}});
        QCOMPARE(call("GET", "/me/sites", 200).array().size(), 3);

        const QJsonObject login{{"username", "admin"}, {"password", "e2e-password"}};
        const auto r = m_store.handle("POST", "/login", QJsonDocument(login).toJson(), {});
        QCOMPARE(r.status, 200);
        QVERIFY(!QJsonDocument::fromJson(r.body)["access_token"].toString().isEmpty());
    }

    void coordinatorRegistersASiteBelowTheLimit() {
        start("admin");
        QFile f(QFINDTESTDATA("../e2e/scenario.json"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        QJsonObject coordinator = root["coordinator"].toObject();
        coordinator["community_site_limit"] = 5;
        root["coordinator"] = coordinator;
        const QString copy = m_dir.filePath("roomy.json");
        QFile out(copy);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(QJsonDocument(root).toJson());
        out.close();
        QString error;
        QVERIFY2(m_store.load(copy, &error), qPrintable(error));

        const QJsonObject site =
            call("POST", "/sites", 200,
                 QJsonObject{{"name", "Yard"}, {"be_url", "https://yard.example"}}).object();
        QVERIFY(!site["be_id"].toString().isEmpty());
        const QJsonArray sites = call("GET", "/me/sites", 200).array();
        QCOMPARE(sites.size(), 4);
        QCOMPARE(sites.at(3)["be_url"].toString(), QStringLiteral("https://yard.example"));
        QCOMPARE(sites.at(2)["pro_required"].toBool(), false);
    }

    void statusNamesTheDeploymentAndTokensCrossEndpoints() {
        start("admin");
        const auto status = m_store.handle("GET", "/status", {}, {});
        QCOMPARE(status.status, 200);
        const QJsonObject s = QJsonDocument::fromJson(status.body).object();
        QCOMPARE(s["state"].toString(), QStringLiteral("ready"));
        QCOMPARE(s["deployment_id"].toString(), QStringLiteral("dep-e2e-work"));
        QCOMPARE(s["issuer"].toString(), QStringLiteral("https://coordinator.work.example"));

        // A second endpoint of the same deployment takes this one's token;
        // one of another deployment does not.
        const QJsonObject login{{"username", "admin"}, {"password", "e2e-password"}};
        const auto r = m_store.handle("POST", "/login", QJsonDocument(login).toJson(), {});
        const QByteArray token =
            "Bearer " + QJsonDocument::fromJson(r.body)["access_token"].toString().toUtf8();
        FakeBackendStore same;
        QString error;
        QVERIFY(same.load(QFINDTESTDATA("../e2e/scenario.json"), &error));
        QCOMPARE(same.handle("GET", "/me/sites", {}, token).status, 200);
        FakeBackendStore other;
        QVERIFY(other.load(QFINDTESTDATA("../e2e/scenario.json"), &error));
        other.setDeployment("dep-other", "https://coordinator.other.example");
        QCOMPARE(other.handle("GET", "/me/sites", {}, token).status, 401);
        QCOMPARE(QJsonDocument::fromJson(other.handle("GET", "/status", {}, {}).body)["deployment_id"]
                     .toString(),
                 QStringLiteral("dep-other"));
        other.setDeployment({}, {});
        QVERIFY(!QJsonDocument::fromJson(other.handle("GET", "/status", {}, {}).body)
                     .object()
                     .contains("deployment_id"));
    }

    void licenseReportsTheEdition() {
        start("viewer");
        QCOMPARE(call("GET", "/system/license", 200)["edition"].toString(),
                 QStringLiteral("community"));
        m_store.setEdition("pro");
        QCOMPARE(call("GET", "/system/license", 200)["edition"].toString(), QStringLiteral("pro"));
    }

    void coverageMergesChunksOfSeveralCameras() {
        start("operator");
        auto since = [](qint64 secondsAgo) {
            return QUrl::toPercentEncoding(
                QDateTime::currentDateTimeUtc().addSecs(-secondsAgo).toString(Qt::ISODate));
        };
        const QByteArray range = "&from=" + since(6 * 3600) + "&to=" + since(0);
        const QJsonObject reply =
            call("GET", "/recordings/coverage?camera_id=cam-front,cam-yard,cam-gone" + range, 200).object();
        const QJsonArray cameras = reply["cameras"].toArray();
        QCOMPARE(cameras.size(), 3);
        // cam-front's two touching chunks become one interval.
        QCOMPARE(cameras.at(0)["intervals"].toArray().size(), 1);
        QVERIFY(!cameras.at(0)["recording"].toBool());
        const QJsonArray yard = cameras.at(1)["intervals"].toArray();
        QCOMPARE(yard.size(), 3);
        QVERIFY(yard.last()["open"].toBool());
        QVERIFY(cameras.at(1)["recording"].toBool());
        // An unknown camera comes back with no intervals.
        QCOMPARE(cameras.at(2)["camera_id"].toString(), QStringLiteral("cam-gone"));
        QVERIFY(cameras.at(2)["intervals"].toArray().isEmpty());
        // Without camera_id every camera is covered; past 7 days is refused.
        QCOMPARE(call("GET", "/recordings/coverage?x=1" + range, 200)["cameras"].toArray().size(), 2);
        call("GET", "/recordings/coverage?from=" + since(8 * 86400) + "&to=" + since(0), 400);

        const QDate today = QDate::currentDate();
        const QByteArray days = "&from=" + today.addDays(-10).toString(Qt::ISODate).toUtf8() +
                                "&to=" + today.addDays(1).toString(Qt::ISODate).toUtf8();
        const QJsonArray rows =
            call("GET", "/recordings/daily-summary?camera_ids=cam-front,cam-yard" + days, 200).array();
        QCOMPARE(rows.size(), 3);
        QCOMPARE(rows.at(0)["camera_id"].toString(), QStringLiteral("cam-front"));
        call("GET", "/recordings/daily-summary?from=2026-01-01&to=2026-01-02", 400);
    }

    void eventsAreAcknowledgedOnce() {
        start("operator");
        // System events, about no camera, come first: they are the newest.
        const QJsonArray open = call("GET", "/events?acknowledged=false", 200)["events"].toArray();
        QCOMPARE(open.size(), 3);
        QVERIFY(open.at(0)["camera_id"].isNull());
        QCOMPARE(open.at(0)["severity"].toString(), QStringLiteral("error"));
        QCOMPARE(call("GET", "/events?type=disk_low", 200)["events"].toArray().size(), 1);
        QJsonObject e = call("GET", "/events?acknowledged=false&camera_id=cam-front", 200)["events"][0].toObject();
        QCOMPARE(e["camera_id"].toString(), QStringLiteral("cam-front"));
        e = call("POST", "/events/evt-1/acknowledge", 200, {{"note", "checked"}}).object();
        QCOMPARE(e["acknowledgement"].toObject()["note"].toString(), QStringLiteral("checked"));
        e = call("POST", "/events/evt-1/acknowledge", 200, {{"note", "again"}}).object();
        QCOMPARE(e["acknowledgement"].toObject()["note"].toString(), QStringLiteral("checked"));
        QVERIFY(call("GET", "/events?acknowledged=false&camera_id=cam-front", 200)["events"].toArray().isEmpty());
        const QJsonObject many = call("POST", "/events/acknowledge", 200,
                                      {{"event_ids", QJsonArray{"evt-1", "nope"}}}).object();
        QCOMPARE(many["not_found"].toArray(), QJsonArray{"nope"});
        start("auditor");
        call("POST", "/events/evt-1/acknowledge", 403, {{"note", "x"}});
    }

    void auditExportChecksItsBody() {
        start("admin");
        QCOMPARE(call("POST", "/audit/export", 403, {{"format", "json"}})["feature"].toString(),
                 QStringLiteral("audit.export"));
        call("POST", "/audit/export", 400, {{"format", "pdf"}});
        call("POST", "/audit/export", 400, {{"colour", "red"}});
        call("POST", "/audit/redactions", 400, {{"ids", QJsonArray{}}});
        const QJsonArray events = call("GET", "/audit/events?q=back%20yard", 200)["events"].toArray();
        QVERIFY(!events.isEmpty());
        QCOMPARE(events.at(0)["target_name"].toString(), QStringLiteral("Back Yard"));
    }
};

QTEST_GUILESS_MAIN(TestFakeBackendStore)
#include "tst_FakeBackendStore.moc"
