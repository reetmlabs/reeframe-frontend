// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "FakeBackendStore.h"

#include <algorithm>

#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrlQuery>

namespace {

const QStringList kSubCollections = {"nodes", "edges", "triggers", "runs"};

QString rfc3339(const QDateTime& time) {
    return time.toUTC().toString(Qt::ISODate);
}

QJsonObject merged(QJsonObject base, const QJsonObject& changes) {
    for (auto it = changes.begin(); it != changes.end(); ++it)
        base.insert(it.key(), it.value());
    return base;
}

} // namespace

bool FakeBackendStore::load(const QString& scenarioPath, QString* error) {
    QFile file(scenarioPath);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = file.errorString();
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (!doc.isObject()) {
        *error = parseError.errorString();
        return false;
    }
    const QJsonObject root = resolveTimes(doc.object()).toObject();
    const QJsonObject user = root["user"].toObject();
    m_username = user["username"].toString();
    m_password = user["password"].toString();
    if (user.contains("role"))
        m_role = user["role"].toString();
    const QJsonObject audit = root["audit"].toObject();
    m_auditEvents = audit["events"].toArray();
    m_auditActions = audit["actions"].toArray();
    m_retentionDays = audit["settings"].toObject().value("retention_days").toInt(90);
    m_maxRetentionDays = audit["settings"].toObject().value("max_retention_days").toInt(90);
    m_storage = root["storage"].toObject();
    m_systemTimezone = root["health"].toObject().value("timezone").toString();
    m_logs = root["logs"].toArray();
    m_users = root["users"].toArray();
    m_health = root["health"].toObject();
    m_settings = root["settings"].toArray();
    m_coordinator = root.contains("coordinator");
    const QJsonObject coordinator = root["coordinator"].toObject();
    m_coordinatorSites = coordinator["sites"].toArray();
    m_communitySiteLimit = coordinator.value("community_site_limit").toInt(2);
    m_deploymentId = coordinator["deployment_id"].toString();
    m_issuer = coordinator["issuer"].toString();
    const QJsonObject license = root["license"].toObject();
    for (auto it = license.begin(); it != license.end(); ++it)
        m_license.insert(it.key(), it.value());

    const QJsonObject collections = root["collections"].toObject();
    for (auto it = collections.begin(); it != collections.end(); ++it)
        m_collections.insert(it.key(), it.value().toArray());
    auto readPerKey = [](const QJsonObject& obj, QHash<QString, QJsonArray>& into) {
        for (auto it = obj.begin(); it != obj.end(); ++it)
            into.insert(it.key(), it.value().toArray());
    };
    readPerKey(root["recordings"].toObject(), m_recordings);
    readPerKey(root["daily_summaries"].toObject(), m_dailySummaries);
    readPerKey(root["events"].toObject(), m_events);
    m_discovery = root["discovery"].toArray();
    const QJsonObject runDetails = root["run_details"].toObject();
    for (auto it = runDetails.begin(); it != runDetails.end(); ++it)
        m_runDetails.insert(it.key(), it.value().toObject());
    return true;
}

FakeBackendStore::Response FakeBackendStore::handle(const QByteArray& method,
                                                    const QByteArray& target,
                                                    const QByteArray& rawBody,
                                                    const QByteArray& authorization) {
    const QUrl url(QString::fromUtf8(target));
    const QString path = url.path();
    QHash<QString, QString> query;
    for (const auto& item : QUrlQuery(url).queryItems(QUrl::FullyDecoded))
        query.insert(item.first, item.second);
    const QJsonDocument bodyDoc = QJsonDocument::fromJson(rawBody);
    const QJsonObject body = bodyDoc.object();

    if (path == "/__fake/requests")
        return json(200, m_requests);
    if (path == "/health")
        return json(200, m_health);

    QJsonObject logged{{"method", QString::fromLatin1(method)},
                       {"path", QString::fromUtf8(target)}};
    if (!bodyDoc.isNull())
        logged["body"] = bodyDoc.isObject() ? QJsonValue(body) : QJsonValue(bodyDoc.array());
    m_requests.append(logged);

    const QStringList parts = path.split('/', Qt::SkipEmptyParts);
    const bool signedInAuth = path == "/auth/me" || path == "/auth/logout";
    if (parts.value(0) == "auth" && !signedInAuth)
        return handleAuth(path, body);
    if (m_coordinator && method == "GET" && path == "/status") {
        QJsonObject status{{"state", "ready"}};
        if (!m_deploymentId.isEmpty()) {
            status["deployment_id"] = m_deploymentId;
            status["issuer"] = m_issuer;
        }
        return json(200, status);
    }
    if (m_coordinator && method == "POST" && (path == "/login" || path == "/refresh"))
        return coordinatorLogin(path, body);
    if (m_coordinator && method == "POST" && path == "/__fake/coordinator/grace") {
        m_refreshGraceSecs = body["seconds"].toInt();
        return json(200, QJsonObject{});
    }
    if (m_coordinator && method == "POST" && path == "/__fake/coordinator/end-sign-in") {
        m_signInEnded = true;
        m_refreshToken.clear();
        return json(200, QJsonObject{});
    }
    // A new event now, for tests of what the app does when one arrives.
    if (path == "/__fake/events" && method == "POST") {
        QJsonObject e{{"id", QStringLiteral("evt-new-%1").arg(++m_newEvents)},
                      {"event_type", body["event_type"].toString("motion_started")},
                      {"severity", "info"},
                      {"occurred_at", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}};
        e["kind"] = e["event_type"];
        const QString key = body["camera_id"].isString() ? body["camera_id"].toString() : QStringLiteral("system");
        QJsonArray list = m_events.value(key);
        list.prepend(e);
        m_events.insert(key, list);
        return json(201, e);
    }
    // Takes the events added above away again.
    if (path == "/__fake/events" && method == "DELETE") {
        for (auto it = m_events.begin(); it != m_events.end(); ++it) {
            QJsonArray kept;
            for (const QJsonValue& v : std::as_const(*it))
                if (!v["id"].toString().startsWith("evt-new-"))
                    kept.append(v);
            *it = kept;
        }
        return json(200, QJsonObject{});
    }
    if (parts.value(0) == "__fake" && parts.value(1) == "exports")
        return {200, QByteArray("fake mp4 export data\n"), "video/mp4"};
    const QByteArray bearer = "Bearer ";
    if (!authorization.startsWith(bearer) ||
        !acceptsToken(QString::fromLatin1(authorization.mid(bearer.size()))))
        return json(401, QJsonObject{{"error", "missing or invalid token"}});
    if (signedInAuth)
        return handleSignedInAuth(path);
    if (m_coordinator && method == "POST" && path == "/logout") {
        // The Coordinator revokes every token of the caller.
        m_issuedTokenSet.clear();
        m_revokedIssuer = true;
        m_signInEnded = true;
        m_refreshToken.clear();
        return {204, {}, {}};
    }
    if (m_coordinator && (parts.value(0) == "sites" || path.startsWith("/me/sites")))
        return handleCoordinator(method, parts, body);
    if (parts.value(0) == "audit")
        return handleAudit(method, path, query, body);
    if (path == "/restream/credentials")
        return json(404, QJsonObject{{"error", "not found"}});
    if (parts.value(0) == "live" && parts.value(1) == "sessions")
        return handleLiveSessions(method, parts, rawBody);
    if (path == "/system/settings")
        return json(200, m_settings);
    if (path == "/system/license")
        return json(200, m_license);
    if (path == "/system/health" || path == "/system/logs")
        return handleSystem(path, query);
    if (parts.value(0) == "roles")
        return handleRoles(method, path);
    if (parts.value(0) == "users" && parts.size() <= 2)
        return handleUsers(method, parts, body);
    if (parts.value(0) == "discovery" && method == "POST")
        return handleDiscovery(path, body);
    if (parts.value(0) == "events")
        return handleEvents(parts, query, body);
    if (parts.value(0) == "cameras" && parts.value(2) == "ptz" && method == "POST") {
        if (!permissions().contains("ptz.control"))
            return forbidden("ptz.control");
        return json(501, QJsonObject{{"error", "PTZ control isn't implemented yet"}});
    }
    if (parts.value(0) == "cameras" && parts.size() >= 3)
        return handleCamera(method, parts, query, body);
    if (method == "GET" && (path == "/recordings/coverage" || path == "/recordings/daily-summary"))
        return handleRecordingQueries(path, query);
    if (parts.value(0) == "recordings" || parts.value(0) == "export-jobs")
        return handleExport(method, parts, body);
    if (parts.value(0) == "pipelines" && parts.size() >= 3 &&
        (parts.value(2) == "trigger" || parts.value(2) == "enable" || parts.value(2) == "disable" ||
         (parts.value(2) == "runs" && parts.size() == 4)))
        return handlePipeline(method, parts, body);
    return handleCollection(method, path, body);
}

FakeBackendStore::Response FakeBackendStore::handleLiveSessions(const QByteArray& method,
                                                                const QStringList& parts,
                                                                const QByteArray& offer) {
    if (m_webRtc != QLatin1String("silent"))
        return {404, "not found", "text/plain"};
    if (method == "DELETE" && parts.size() == 3)
        return {204, {}, {}};
    if (method != "POST" || parts.size() != 2)
        return {405, "method not allowed", "text/plain"};
    // The offer turned around: the same media, sent instead of received, and
    // no candidates, so ICE has nowhere to go.
    QStringList answer;
    for (QString line : QString::fromUtf8(offer).split(QRegularExpression("\r?\n"))) {
        if (line.isEmpty() || line.startsWith("a=candidate") || line.startsWith("a=end-of-candidates"))
            continue;
        if (line == "a=setup:actpass")
            line = "a=setup:active";
        else if (line == "a=recvonly")
            line = "a=sendonly";
        answer.append(line);
    }
    Response r{201, (answer.join("\r\n") + "\r\n").toUtf8(), "application/sdp"};
    r.location = QStringLiteral("/live/sessions/%1").arg(++m_liveSessions).toUtf8();
    return r;
}

FakeBackendStore::Response FakeBackendStore::handleAuth(const QString& path,
                                                        const QJsonObject& body) {
    if (path == "/auth/setup") {
        if (m_setupToken.isEmpty())
            return json(409, QJsonObject{{"error", "a user already exists"}});
        if (body["setup_token"].toString().isEmpty())
            return json(401, QJsonObject{{"error", "setup token required"}});
        if (body["setup_token"].toString() != m_setupToken)
            return json(403, QJsonObject{{"error", "invalid setup token"}});
        m_setupToken.clear();
        m_username = body["username"].toString();
        m_password = body["password"].toString();
        m_role = QStringLiteral("admin");
        logAudit("auth.setup", "Created the first user", "success");
        return json(200, QJsonObject{{"access_token", issueToken()},
                                     {"refresh_token", "refresh-" + QString::number(m_issuedTokens)},
                                     {"user", QJsonObject{{"username", m_username}, {"role", m_role}}}});
    }
    // Nobody can sign in before setup.
    if (path == "/auth/login" && !m_setupToken.isEmpty())
        return json(401, QJsonObject{{"error", "invalid username or password"}});
    if (path == "/auth/login" && (body["username"].toString() != m_username ||
                                  body["password"].toString() != m_password))
        return json(401, QJsonObject{{"error", "invalid username or password"}});
    if (path != "/auth/login" && path != "/auth/refresh")
        return notFound();
    if (path == "/auth/login")
        logAudit("auth.sign_in", "Signed in", "success");
    return json(200, QJsonObject{{"access_token", issueToken()},
                                 {"refresh_token", "refresh-" + QString::number(m_issuedTokens)},
                                 {"user", QJsonObject{{"username", m_username}, {"role", m_role}}}});
}

FakeBackendStore::Response FakeBackendStore::coordinatorLogin(const QString& path,
                                                              const QJsonObject& body) {
    if (path == "/login") {
        if (body["username"].toString() != m_username || body["password"].toString() != m_password)
            return json(401, QJsonObject{{"error", "invalid username or password"}});
        m_replacedRefreshTokens.clear();
        m_signInEnded = false;
    } else {
        const QString presented = body["refresh_token"].toString();
        const bool current = presented == m_refreshToken ||
                             (m_refreshToken.isEmpty() && !m_signInEnded && !presented.isEmpty());
        if (!current) {
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            const auto replaced = m_replacedRefreshTokens.constFind(presented);
            if (replaced == m_replacedRefreshTokens.constEnd() || m_signInEnded)
                return json(401, QJsonObject{{"error", "invalid refresh token"}});
            if (now - replaced.value() > m_refreshGraceSecs * 1000LL) {
                // Reuse: the whole sign-in ends.
                m_signInEnded = true;
                m_refreshToken.clear();
                return json(401, QJsonObject{{"error", "invalid refresh token"}});
            }
            // Within the grace time: the current token, not replaced again.
            return json(200, QJsonObject{{"access_token", issueToken()},
                                         {"expires_in", 3600},
                                         {"refresh_token", m_refreshToken}});
        }
        if (!m_refreshToken.isEmpty())
            m_replacedRefreshTokens.insert(m_refreshToken, QDateTime::currentMSecsSinceEpoch());
    }
    const QString access = issueToken();
    m_refreshToken = "refresh-" + QString::number(m_issuedTokens);
    return json(200, QJsonObject{{"access_token", access},
                                 {"expires_in", 3600},
                                 {"refresh_token", m_refreshToken}});
}

bool FakeBackendStore::siteProRequired(int index) const {
    return index >= m_communitySiteLimit && m_license["edition"].toString() != "pro";
}

void FakeBackendStore::setCameraPrefix(const QString& prefix) {
    QJsonArray cameras = m_collections.value("/cameras");
    for (int i = 0; i < cameras.size(); ++i) {
        QJsonObject cam = cameras.at(i).toObject();
        cam["name"] = prefix + " " + cam["name"].toString();
        cameras[i] = cam;
    }
    m_collections["/cameras"] = cameras;
}

void FakeBackendStore::setTimezone(const QString& timezone) {
    for (int i = 0; i < m_settings.size(); ++i)
        if (m_settings.at(i)["key"].toString() == "recordings.timezone")
            m_settings.removeAt(i--);
    m_settings.append(QJsonObject{{"key", "recordings.timezone"}, {"value", timezone}});
}

void FakeBackendStore::setAvailableBytes(qint64 bytes) {
    m_storage["available_bytes"] = bytes;
}

FakeBackendStore::Response FakeBackendStore::handleCoordinator(const QByteArray& method,
                                                               const QStringList& parts,
                                                               const QJsonObject& body) {
    const QString communityLimit =
        QStringLiteral("Community supports up to %1 sites").arg(m_communitySiteLimit);
    // GET /me/sites
    if (method == "GET" && parts == QStringList{"me", "sites"}) {
        QJsonArray sites;
        for (int i = 0; i < m_coordinatorSites.size(); ++i) {
            QJsonObject site = m_coordinatorSites.at(i).toObject();
            if (site["be_url"].toString().isEmpty())
                site["be_url"] = m_baseUrl;
            site["online"] = true;
            site["pro_required"] = siteProRequired(i);
            sites.append(site);
        }
        return json(200, sites);
    }
    // POST /me/sites/{be_id}/token
    if (method == "POST" && parts.size() == 4 && parts.value(3) == "token") {
        for (int i = 0; i < m_coordinatorSites.size(); ++i) {
            if (m_coordinatorSites.at(i)["be_id"].toString() != parts.value(2))
                continue;
            if (siteProRequired(i))
                return proRequired("multi_site", communityLimit);
            return json(200,
                        QJsonObject{{"access_token", issueToken()},
                                    {"user", QJsonObject{{"username", m_username},
                                                         {"role", m_role}}}});
        }
        return notFound();
    }
    // POST /sites, admins only
    if (method == "POST" && parts == QStringList{"sites"}) {
        if (m_role != "admin")
            return json(403, QJsonObject{{"error", "admin only"}});
        if (body["be_url"].toString().trimmed().isEmpty())
            return json(400, QJsonObject{{"error", "be_url must not be empty"}});
        // This Coordinator is configured with a Learn more link.
        if (m_coordinatorSites.size() >= m_communitySiteLimit)
            return proRequired("multi_site", communityLimit, "https://pro.example.test/sites");
        const QJsonObject site{{"be_id", nextId("site")},
                               {"name", body["name"].toString()},
                               {"be_url", body["be_url"].toString()}};
        m_coordinatorSites.append(site);
        return json(200, site);
    }
    return notFound();
}

QStringList FakeBackendStore::permissionsFor(const QString& role) {
    // The backend's fixed role table.
    QStringList p{"cameras.read", "live.view", "recordings.read", "events.read", "layouts.read"};
    if (role == "admin" || role == "operator")
        p << "recordings.export" << "events.acknowledge" << "pipelines.run";
    if (role != "viewer")
        p << "pipelines.read" << "sources.read" << "destinations.read" << "contacts.read";
    if (role == "admin" || role == "auditor")
        p << "settings.read" << "users.read" << "audit.read";
    if (role != "viewer")
        p << "health.read";
    if (role == "admin" || role == "operator")
        p << "ptz.control";
    if (role == "admin")
        p << "cameras.write" << "pipelines.write" << "sources.write" << "destinations.write"
          << "contacts.write" << "layouts.write" << "settings.write" << "users.manage";
    return p;
}

void FakeBackendStore::logAudit(const QString& action, const QString& label,
                                const QString& result) {
    m_auditEvents.prepend(QJsonObject{
        {"id", nextId("audit")},
        {"occurred_at", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {"user_id", "user-1"}, {"user_name", m_username}, {"user_role", m_role},
        {"action", action}, {"action_label", label}, {"target_type", "user"},
        {"target_id", "user-1"}, {"target_name", m_username}, {"result", result},
        {"client_addr", "127.0.0.1"},
        {"detail", QJsonObject{}}});
}

FakeBackendStore::Response FakeBackendStore::handleSignedInAuth(const QString& path) {
    if (path == "/auth/logout") {
        logAudit("auth.sign_out", "Signed out", "success");
        return {204, {}};
    }
    return json(200, QJsonObject{{"id", "user-1"}, {"username", m_username}, {"role", m_role},
                                 {"enabled", true},
                                 {"permissions", QJsonArray::fromStringList(permissions())}});
}

FakeBackendStore::Response FakeBackendStore::forbidden(const QString& permission) const {
    return json(403, QJsonObject{{"error", "your role does not allow this"},
                                 {"code", "forbidden"}, {"permission", permission}});
}

FakeBackendStore::Response FakeBackendStore::proRequired(const QString& feature,
                                                         const QString& message,
                                                         const QString& learnMoreUrl) {
    QJsonObject body{{"code", "pro_required"}, {"message", message}, {"feature", feature}};
    if (!learnMoreUrl.isEmpty())
        body.insert("learn_more_url", learnMoreUrl);
    return json(403, body);
}

FakeBackendStore::Response FakeBackendStore::handleRoles(const QByteArray& method,
                                                         const QString& path) {
    const bool writes = method != "GET";
    if (!permissions().contains(writes ? "users.manage" : "users.read"))
        return forbidden(writes ? "users.manage" : "users.read");
    if (writes)
        return proRequired("roles.custom", "Custom roles need Reeframe Pro.");
    // The backend's fixed roles, each with the permissions of its role table.
    QJsonArray roles;
    const QList<std::pair<QString, QString>> fixed{
        {"admin", "Everything, including users and settings."},
        {"auditor", "Reads everything, changes nothing."},
        {"operator", "Watches, exports and runs pipelines."},
        {"viewer", "Watches live and recorded video."}};
    for (const auto& [id, description] : fixed) {
        QString name = id;
        name[0] = name[0].toUpper();
        roles.append(QJsonObject{{"id", id}, {"name", name}, {"description", description},
                                 {"built_in", true},
                                 {"permissions", QJsonArray::fromStringList(permissionsFor(id))}});
    }
    if (path == "/roles")
        return json(200, roles);
    const QString id = path.section('/', 2, 2);
    for (const QJsonValue& r : roles)
        if (r["id"].toString() == id)
            return json(200, r);
    return notFound();
}

FakeBackendStore::Response FakeBackendStore::handleUsers(const QByteArray& method,
                                                         const QStringList& parts,
                                                         const QJsonObject& body) {
    const QString now = rfc3339(QDateTime::currentDateTimeUtc());
    const QJsonObject self{{"id", "user-1"}, {"username", m_username}, {"role", m_role},
                           {"enabled", true}, {"created_at", rfc3339(m_startedAt)},
                           {"updated_at", rfc3339(m_startedAt)}};
    const QString id = parts.value(1);
    const bool own = id == "user-1";
    // Anyone may read and change themselves; everything else is users.manage.
    if (!own && !permissions().contains(method == "GET" ? "users.read" : "users.manage"))
        return forbidden(method == "GET" ? "users.read" : "users.manage");
    if (parts.size() == 1 && method == "GET") {
        QJsonArray all{self};
        for (const QJsonValue& u : m_users)
            all.append(u);
        return json(200, all);
    }
    if (parts.size() == 1 && method == "POST") {
        const QString name = body["username"].toString().trimmed();
        if (name.isEmpty() || body["password"].toString().size() < 8)
            return json(400, QJsonObject{{"error", "username and a password of 8 characters are needed"}});
        if (name == m_username)
            return json(409, QJsonObject{{"error", "username already taken"}});
        for (const QJsonValue& u : m_users)
            if (u["username"].toString() == name)
                return json(409, QJsonObject{{"error", "username already taken"}});
        const QJsonObject user{{"id", nextId("user")}, {"username", name},
                               {"role", body["role"].toString("viewer")}, {"enabled", true},
                               {"created_at", now}, {"updated_at", now}};
        m_users.append(user);
        logAudit("user.create", "Created user", "success");
        return json(201, user);
    }
    if (own) {
        if (method == "GET")
            return json(200, self);
        if (method == "PATCH") {
            if (body.contains("password")) {
                if (body["current_password"].toString() != m_password)
                    return json(400, QJsonObject{{"error", "the current password is wrong"}});
                m_password = body["password"].toString();
            }
            if (body.contains("role") || body.contains("enabled"))
                return json(409, QJsonObject{{"error", "you can't change your own role or disable yourself"}});
            return json(200, self);
        }
        return json(409, QJsonObject{{"error", "you can't delete yourself"}});
    }
    for (int i = 0; i < m_users.size(); ++i) {
        QJsonObject user = m_users.at(i).toObject();
        if (user["id"].toString() != id)
            continue;
        if (method == "GET")
            return json(200, user);
        if (method == "DELETE") {
            m_users.removeAt(i);
            logAudit("user.delete", "Deleted user", "success");
            return {204, {}, {}};
        }
        for (const char* key : {"username", "role", "enabled"})
            if (body.contains(key))
                user[key] = body[key];
        user["updated_at"] = now;
        m_users.replace(i, user);
        logAudit("user.update", "Changed user", "success");
        return json(200, user);
    }
    return notFound();
}

FakeBackendStore::Response FakeBackendStore::handleSystem(const QString& path,
                                                          const QHash<QString, QString>& query) {
    if (!permissions().contains("health.read"))
        return forbidden("health.read");
    if (path == "/system/health") {
        QJsonArray cameras;
        for (const QJsonValue& v : m_collections.value("/cameras")) {
            const QJsonObject c = v.toObject();
            const bool enabled = c.value("enabled").toBool(true);
            cameras.append(QJsonObject{{"id", c["id"]}, {"name", c["name"]}, {"enabled", enabled},
                                       {"running", enabled},
                                       {"recording", c.value("recording").toBool()}});
        }
        return json(200, QJsonObject{
            {"status", "ok"}, {"version", m_health.value("version").toString()},
            {"uptime_secs", m_startedAt.secsTo(QDateTime::currentDateTimeUtc())},
            {"database", QJsonObject{{"ok", true}, {"error", QJsonValue::Null}}},
            {"memory", QJsonObject{{"total_bytes", 16LL << 30}, {"available_bytes", 6LL << 30}}},
            {"process", QJsonObject{{"cpu_percent", 12.5}, {"rss_bytes", 310LL << 20}}},
            {"storage", m_storage.isEmpty() ? QJsonValue::Null : QJsonValue(m_storage)},
            {"timezone", m_systemTimezone.isEmpty() ? QJsonValue::Null : QJsonValue(m_systemTimezone)},
            {"cameras", cameras}});
    }
    static const QStringList levels{"error", "warn", "info", "debug", "trace"};
    const int least = levels.indexOf(query.value("level", "info"));
    bool limitOk = true;
    const int limit = query.contains("limit") ? query.value("limit").toInt(&limitOk) : 200;
    if (least < 0 || !limitOk || limit < 1 || limit > 1000)
        return json(400, QJsonObject{{"error", "bad level or limit"}});
    const qint64 after = query.value("after", "-1").toLongLong();
    QJsonArray lines;
    for (const QJsonValue& v : m_logs) {  // the scenario keeps them newest first
        const QJsonObject line = v.toObject();
        if (levels.indexOf(line["level"].toString()) > least ||
            line["seq"].toInteger() <= after)
            continue;
        if (lines.size() == limit)
            break;
        lines.append(line);
    }
    return json(200, QJsonObject{{"lines", lines}});
}

FakeBackendStore::Response FakeBackendStore::handleEvents(const QStringList& parts,
                                                          const QHash<QString, QString>& query,
                                                          const QJsonObject& body) {
    const bool acknowledge = parts.last() == "acknowledge";
    if (!permissions().contains(acknowledge ? "events.acknowledge" : "events.read"))
        return forbidden(acknowledge ? "events.acknowledge" : "events.read");
    const QJsonObject ack{{"at", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                          {"user_id", "user-1"}, {"user_name", m_username},
                          {"note", body.value("note").isString() ? body["note"] : QJsonValue()}};
    // Acknowledges the event with this id if it exists; its first one stays.
    auto mark = [this, &ack](const QString& id, QJsonObject* found) {
        for (auto it = m_events.begin(); it != m_events.end(); ++it)
            for (int i = 0; i < it->size(); ++i) {
                QJsonObject e = it->at(i).toObject();
                if (e["id"].toString() != id)
                    continue;
                if (e.value("acknowledgement").isNull() || !e.contains("acknowledgement"))
                    e["acknowledgement"] = ack;
                e["camera_id"] = it.key() == "system" ? QJsonValue() : QJsonValue(it.key());
                if (!e.contains("severity"))
                    e["severity"] = "info";
                it->replace(i, e);
                if (found)
                    *found = e;
                return true;
            }
        return false;
    };
    if (acknowledge && parts.size() == 3) {
        QJsonObject event;
        if (!mark(parts.value(1), &event))
            return notFound();
        logAudit("event.acknowledge", "Event acknowledged", "success");
        return json(200, event);
    }
    if (acknowledge) {
        if (!body.value("event_ids").isArray())
            return json(400, QJsonObject{{"error", "event_ids is required"}});
        QJsonArray done, missing;
        for (const QJsonValue& id : body["event_ids"].toArray())
            (mark(id.toString(), nullptr) ? done : missing).append(id);
        logAudit("event.acknowledge", "Event acknowledged", "success");
        return json(200, QJsonObject{{"acknowledged", done}, {"not_found", missing}});
    }
    if (parts.size() != 1)
        return notFound();
    const QStringList cameras = query.value("camera_id").split(',', Qt::SkipEmptyParts);
    const QStringList types = query.value("type").split(',', Qt::SkipEmptyParts);
    QList<QJsonObject> all;
    // Events under "system" are about no camera, such as a full disk.
    for (auto it = m_events.cbegin(); it != m_events.cend(); ++it) {
        const bool system = it.key() == "system";
        if (!cameras.isEmpty() && (system || !cameras.contains(it.key())))
            continue;
        for (const QJsonValue& v : inRange(*it, query, "occurred_at", "occurred_at")) {
            QJsonObject e = v.toObject();
            if (!types.isEmpty() && !types.contains(e["event_type"].toString()))
                continue;
            e["camera_id"] = system ? QJsonValue() : QJsonValue(it.key());
            if (!e.contains("severity"))
                e["severity"] = "info";
            if (!e.contains("acknowledgement"))
                e["acknowledgement"] = QJsonValue::Null;
            const bool acked = !e["acknowledgement"].isNull();
            if (query.contains("acknowledged") && acked != (query.value("acknowledged") == "true"))
                continue;
            all.append(e);
        }
    }
    std::sort(all.begin(), all.end(), [](const QJsonObject& a, const QJsonObject& b) {
        return a["occurred_at"].toString() > b["occurred_at"].toString();
    });
    // Pages of limit events, 50 by default and 200 at most; the cursor is an offset.
    const int limit = std::clamp(query.value("limit", "50").toInt(), 1, 200);
    const int offset = std::max(0, query.value("cursor").toInt());
    QJsonArray page;
    for (int i = offset; i < std::min<int>(all.size(), offset + limit); ++i)
        page.append(all.at(i));
    const int next = offset + limit;
    return json(200, QJsonObject{{"events", page},
                                 {"next_cursor", next < all.size() ? QJsonValue(QString::number(next))
                                                                   : QJsonValue::Null}});
}

FakeBackendStore::Response FakeBackendStore::handleAudit(const QByteArray& method,
                                                         const QString& path,
                                                         const QHash<QString, QString>& query,
                                                         const QJsonObject& body) {
    const QStringList granted = permissions();
    const bool writes = (path == "/audit/settings" && method == "PATCH") ||
                        path == "/audit/redactions";
    if (!granted.contains("audit.read"))
        return forbidden("audit.read");
    if (writes && !granted.contains("settings.write"))
        return forbidden("settings.write");

    if (path == "/audit/actions")
        return json(200, m_auditActions);
    if (path == "/audit/settings") {
        if (method == "PATCH") {
            const int days = body["retention_days"].toInt();
            if (days < 1)
                return json(400, QJsonObject{{"error", "retention_days must be at least 1"}});
            if (days > m_maxRetentionDays)
                return proRequired("audit.long_retention",
                                   QString("Keeping the activity log longer than %1 days needs "
                                           "Reeframe Pro.").arg(m_maxRetentionDays));
            m_retentionDays = days;
        }
        return json(200, QJsonObject{{"retention_days", m_retentionDays},
                                     {"max_retention_days", m_maxRetentionDays},
                                     {"tamper_proof", false}});
    }
    if (path == "/audit/export") {
        static const QStringList known{"from", "to", "user", "action", "target_type",
                                       "target_id", "result", "q", "format"};
        for (auto it = body.begin(); it != body.end(); ++it)
            if (!known.contains(it.key()))
                return json(400, QJsonObject{{"error", "unknown field " + it.key()}});
        const QString format = body.value("format").toString("csv");
        if (format != "csv" && format != "json")
            return json(400, QJsonObject{{"error", "format must be csv or json"}});
        return proRequired("audit.export", "Exporting the activity log needs Reeframe Pro.");
    }
    if (path == "/audit/reports")
        return proRequired("audit.compliance_reports", "Compliance reports need Reeframe Pro.");
    if (path == "/audit/redactions" && !body.value("event_ids").isArray())
        return json(400, QJsonObject{{"error", "event_ids is required"}});
    if (path == "/audit/redactions")
        return proRequired("audit.redaction", "Redacting activity log entries needs Reeframe Pro.");
    if (path != "/audit/events")
        return notFound();

    bool limitOk = true;
    const int limit = query.contains("limit") ? query.value("limit").toInt(&limitOk) : 50;
    if (!limitOk || limit < 1 || limit > 200)
        return json(400, QJsonObject{{"error", "limit must be between 1 and 200"}});
    const QDateTime from = QDateTime::fromString(query.value("from"), Qt::ISODate);
    const QDateTime to = QDateTime::fromString(query.value("to"), Qt::ISODate);
    const QStringList actions = query.value("action").split(',', Qt::SkipEmptyParts);
    const QString q = query.value("q");
    QJsonArray matching;
    for (const QJsonValue& v : m_auditEvents) {
        const QJsonObject e = v.toObject();
        const QDateTime at = QDateTime::fromString(e["occurred_at"].toString(), Qt::ISODate);
        if ((from.isValid() && at < from) || (to.isValid() && at >= to))
            continue;
        if (query.contains("user") && e["user_id"].toString() != query.value("user") &&
            e["user_name"].toString() != query.value("user"))
            continue;
        if (!actions.isEmpty() && !actions.contains(e["action"].toString()))
            continue;
        if (query.contains("result") && e["result"].toString() != query.value("result"))
            continue;
        if (query.contains("target_type") && e["target_type"].toString() != query.value("target_type"))
            continue;
        if (query.contains("target_id") && e["target_id"].toString() != query.value("target_id"))
            continue;
        if (!q.isEmpty()) {
            const QString hay = QStringList{e["user_name"].toString(), e["action"].toString(),
                                            e["action_label"].toString(), e["target_id"].toString(),
                                            e["target_name"].toString(),
                                            e["client_addr"].toString()}.join('\n');
            if (!hay.contains(q, Qt::CaseInsensitive))
                continue;
        }
        matching.append(e);
    }
    const int offset = query.value("cursor").toInt();
    QJsonArray page;
    for (int i = offset; i < matching.size() && page.size() < limit; ++i)
        page.append(matching.at(i));
    const int next = offset + page.size();
    return json(200, QJsonObject{{"events", page},
                                 {"next_cursor", next < matching.size() ? QJsonValue(QString::number(next))
                                                                        : QJsonValue(QJsonValue::Null)}});
}

FakeBackendStore::Response FakeBackendStore::handleCamera(const QByteArray& method,
                                                          const QStringList& parts,
                                                          const QHash<QString, QString>& query,
                                                          const QJsonObject& body) {
    const QString id = parts.value(1);
    const QString action = parts.mid(2).join('/');
    const int index = indexOf("/cameras", id);
    if (index < 0)
        return notFound();
    if (action == "restream/start" && method == "POST") {
        const QString quality = query.value("quality", "sub");
        // Port 1 refuses at once, so tiles show their reconnect state quickly.
        if (!m_restreamFingerprint.isEmpty())
            return json(200, QJsonObject{
                                 {"restream_url", QString("rtsps://127.0.0.1:1/%1/%2").arg(id, quality)},
                                 {"scheme", "rtsps"},
                                 {"tls_fingerprint_sha256", m_restreamFingerprint}});
        return json(200, QJsonObject{{"restream_url",
                                      QString("rtsp://127.0.0.1:1/%1/%2").arg(id, quality)},
                                     {"scheme", "rtsp"}});
    }
    if (action == "restream/stop")
        return json(200, QJsonObject{});
    if ((action == "recording/start" || action == "recording/stop") && method == "POST") {
        QJsonArray& cameras = m_collections["/cameras"];
        QJsonObject camera = cameras.at(index).toObject();
        camera["recording"] = action == "recording/start";
        camera["desired_recording"] = action == "recording/start";
        cameras.replace(index, camera);
        return json(200, camera);
    }
    if (action == "retention-policy") {
        QJsonObject policy = m_retention.value(
            id, QJsonObject{{"retention_days", QJsonValue()},
                            {"retention_disk_threshold_percent", QJsonValue()}});
        if (method == "PATCH") {
            if (!permissions().contains("cameras.write"))
                return forbidden("cameras.write");
            for (auto it = body.begin(); it != body.end(); ++it)
                policy[it.key()] = it.value();
            m_retention.insert(id, policy);
        }
        return json(200, policy);
    }
    if (action == "recordings")
        return json(200, inRange(m_recordings.value(id), query, "start_time", "end_time"));
    if (action == "recordings/daily-summary")
        return json(200, m_dailySummaries.value(id));
    if (action == "events")
        return json(200, inRange(m_events.value(id), query, "occurred_at", "occurred_at"));
    if (action == "playback")
        return json(404, QJsonObject{{"nearest_before", QJsonValue::Null},
                                     {"nearest_after", QJsonValue::Null}});
    return notFound();
}

// ONVIF discovery: probe lists the scenario's devices; resolve gives a
// device's stream addresses, refusing a wrong login when it has one.
FakeBackendStore::Response FakeBackendStore::handleDiscovery(const QString& path,
                                                             const QJsonObject& body) {
    if (!permissions().contains("cameras.write"))
        return forbidden("cameras.write");
    if (path == "/discovery/onvif/probe") {
        QJsonArray out;
        for (const QJsonValue& v : std::as_const(m_discovery))
            out.append(QJsonObject{{"xaddr", v["xaddr"]}, {"scopes", v["scopes"]}});
        return json(200, out);
    }
    if (path == "/discovery/onvif/resolve") {
        for (const QJsonValue& v : std::as_const(m_discovery)) {
            if (v["xaddr"] != body["xaddr"])
                continue;
            if (v["username"].isString() && (body["username"] != v["username"] ||
                                             body["password"] != v["password"]))
                return json(502, QJsonObject{{"error", "The camera refused the user name or password."}});
            return json(200, QJsonObject{{"main_rtsp_url", v["main_rtsp_url"]},
                                         {"sub_rtsp_url", v["sub_rtsp_url"]}});
        }
        return notFound();
    }
    return notFound();
}

FakeBackendStore::Response FakeBackendStore::handlePipeline(const QByteArray& method,
                                                            const QStringList& parts,
                                                            const QJsonObject& body) {
    const QString pipelineId = parts.value(1);
    const QString runs = "/pipelines/" + pipelineId + "/runs";
    if ((parts.value(2) == "enable" || parts.value(2) == "disable") && method == "POST") {
        const int index = indexOf("/pipelines", pipelineId);
        if (index < 0)
            return notFound();
        QJsonArray& pipelines = m_collections["/pipelines"];
        QJsonObject pipeline = pipelines.at(index).toObject();
        pipeline["enabled"] = parts.value(2) == "enable";
        pipelines.replace(index, pipeline);
        return json(200, pipeline);
    }
    if (parts.value(2) == "trigger" && method == "POST") {
        const QString now = rfc3339(QDateTime::currentDateTimeUtc());
        const QJsonObject run{{"id", nextId("run")},
                              {"pipeline_id", pipelineId},
                              {"status", "completed"},
                              {"trigger_type", "manual"},
                              {"trigger_payload", body},
                              {"triggered_at", now},
                              {"completed_at", now},
                              {"error", QJsonValue::Null}};
        m_collections[runs].prepend(run);
        return json(201, run);
    }
    const QString runId = parts.value(3);
    if (m_runDetails.contains(runId))
        return json(200, m_runDetails.value(runId));
    const int index = indexOf(runs, runId);
    if (index < 0)
        return notFound();
    QJsonObject run = m_collections[runs].at(index).toObject();
    run["nodes"] = QJsonArray();
    return json(200, run);
}

// GET /recordings/coverage merges each camera's chunks into intervals
// clipped to a window of at most 7 days; GET /recordings/daily-summary
// returns the scenario's daily rows of several cameras. Unknown cameras get
// empty intervals or no rows.
FakeBackendStore::Response FakeBackendStore::handleRecordingQueries(
    const QString& path, const QHash<QString, QString>& query) {
    if (!permissions().contains("recordings.read"))
        return forbidden("recordings.read");
    if (path == "/recordings/daily-summary") {
        const QStringList cameras = query.value("camera_ids").split(',', Qt::SkipEmptyParts);
        const QString from = query.value("from");
        const QString to = query.value("to");
        if (cameras.isEmpty() || from.isEmpty() || to.isEmpty())
            return json(400, QJsonObject{{"error", "camera_ids, from and to are required"}});
        QJsonArray rows;
        for (const QString& id : cameras)
            for (const QJsonValue& v : resolveTimes(m_dailySummaries.value(id)).toArray()) {
                QJsonObject row = v.toObject();
                const QString date = row["date"].toString();
                if (date < from || date >= to)
                    continue;
                row["camera_id"] = id;
                rows.append(row);
            }
        return json(200, rows);
    }

    const QDateTime from = QDateTime::fromString(query.value("from"), Qt::ISODateWithMs);
    const QDateTime to = QDateTime::fromString(query.value("to"), Qt::ISODateWithMs);
    if (!from.isValid() || !to.isValid() || to <= from)
        return json(400, QJsonObject{{"error", "from and to are required, from before to"}});
    if (from.secsTo(to) > 7 * 24 * 3600)
        return json(400, QJsonObject{{"error", "the window is at most 7 days"}});
    QStringList cameras = query.value("camera_id").split(',', Qt::SkipEmptyParts);
    if (cameras.isEmpty()) {
        cameras = m_recordings.keys();
        cameras.sort();
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QJsonArray out;
    for (const QString& id : cameras) {
        struct Interval {
            QDateTime start, end;
            bool open;
        };
        QList<Interval> chunks;
        for (const QJsonValue& v : inRange(m_recordings.value(id), query, "start_time", "end_time")) {
            const QJsonObject o = v.toObject();
            const bool open = !o["end_time"].isString();
            chunks.append({QDateTime::fromString(o["start_time"].toString(), Qt::ISODateWithMs),
                           open ? now : QDateTime::fromString(o["end_time"].toString(), Qt::ISODateWithMs),
                           open});
        }
        std::sort(chunks.begin(), chunks.end(),
                  [](const Interval& a, const Interval& b) { return a.start < b.start; });
        // Gaps of up to 5 seconds are joined.
        QList<Interval> merged;
        for (const Interval& c : chunks) {
            if (!merged.isEmpty() && merged.last().end.secsTo(c.start) <= 5) {
                merged.last().end = std::max(merged.last().end, c.end);
                merged.last().open = merged.last().open || c.open;
            } else {
                merged.append(c);
            }
        }
        QJsonArray intervals;
        bool recording = false;
        for (const Interval& m : std::as_const(merged)) {
            recording = recording || m.open;
            intervals.append(QJsonObject{{"start", rfc3339(std::max(m.start, from))},
                                         {"end", rfc3339(std::min(m.end, to))},
                                         {"open", m.open}});
        }
        out.append(QJsonObject{{"camera_id", id}, {"recording", recording}, {"intervals", intervals}});
    }
    return json(200, QJsonObject{{"from", rfc3339(from)}, {"to", rfc3339(to)}, {"cameras", out}});
}

FakeBackendStore::Response FakeBackendStore::handleExport(const QByteArray& method,
                                                          const QStringList& parts,
                                                          const QJsonObject& body) {
    if (parts.value(0) == "recordings" && parts.value(1) == "export" && method == "POST") {
        const QString id = nextId("export");
        QJsonObject job{{"id", id},
                        {"camera_id", body["camera_id"]},
                        {"from", body["from"]},
                        {"to", body["to"]},
                        {"status", "pending"},
                        {"download_url", QJsonValue::Null},
                        {"size_bytes", QJsonValue::Null},
                        {"error", QJsonValue::Null}};
        m_exportJobs.insert(id, job);
        return json(201, job);
    }
    if (parts.value(0) == "export-jobs" && m_exportJobs.contains(parts.value(1))) {
        // A job finishes on its first poll.
        QJsonObject job = m_exportJobs.value(parts.value(1));
        job["status"] = "completed";
        job["download_url"] = m_baseUrl + "/__fake/exports/" + job["id"].toString() + ".mp4";
        job["size_bytes"] = 21;
        m_exportJobs.insert(job["id"].toString(), job);
        return json(200, job);
    }
    return notFound();
}

FakeBackendStore::Response FakeBackendStore::handleCollection(const QByteArray& method,
                                                              const QString& path,
                                                              const QJsonObject& body) {
    if (isCollection(path)) {
        if (method == "GET")
            return json(200, m_collections.value(path));
        if (method != "POST")
            return json(405, QJsonObject{{"error", "method not allowed"}});
        const QString segment = path.section('/', -1);
        QJsonObject item = body;
        item["id"] = nextId(segment.left(segment.size() - 1));
        item["created_at"] = rfc3339(QDateTime::currentDateTimeUtc());
        if (path == "/cameras") {
            const QString id = item["id"].toString();
            item.insert("enabled", body.contains("enabled") ? body["enabled"] : true);
            item["recording"] = false;
            if (!m_stoppedRestreams) {
                item["main_restream_url"] = QString("rtsp://127.0.0.1:1/%1/main").arg(id);
                item["sub_restream_url"] = QString("rtsp://127.0.0.1:1/%1/sub").arg(id);
            }
        }
        if (path == "/pipelines") {
            item.insert("enabled", false);
            item.insert("validation_error_count", 0);
            item.insert("validation_warning_count", 0);
        }
        m_collections[path].append(item);
        return json(201, item);
    }

    const QString collection = path.section('/', 0, -2);
    const QString id = path.section('/', -1);
    if (!isCollection(collection))
        return notFound();
    const int index = indexOf(collection, id);
    if (index < 0)
        return notFound();
    QJsonArray& items = m_collections[collection];
    if (method == "GET")
        return json(200, items.at(index));
    if (method == "PATCH" || method == "PUT") {
        const QJsonObject item = merged(items.at(index).toObject(), body);
        items.replace(index, item);
        return json(200, item);
    }
    if (method == "DELETE") {
        items.removeAt(index);
        return {204, {}, {}};
    }
    return json(405, QJsonObject{{"error", "method not allowed"}});
}

QString FakeBackendStore::issueToken() {
    // A decodable JWT whose expiry is far enough out that the app's renewal
    // timer stays quiet for the length of a test.
    QJsonObject claims{{"exp", QDateTime::currentSecsSinceEpoch() + 3600},
                       {"n", ++m_issuedTokens}};
    if (!m_issuer.isEmpty())
        claims["iss"] = m_issuer;
    const QByteArray payload = QJsonDocument(claims).toJson(QJsonDocument::Compact).toBase64(
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    const QString token = QString::fromLatin1("e30." + payload + ".sig");
    m_issuedTokenSet.insert(token);
    return token;
}

bool FakeBackendStore::acceptsToken(const QString& token) const {
    if (m_issuedTokenSet.contains(token))
        return true;
    // Another endpoint of the same deployment issued it.
    if (m_issuer.isEmpty() || m_revokedIssuer)
        return false;
    const QByteArray payload = QByteArray::fromBase64(
        token.section('.', 1, 1).toLatin1(),
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    return QJsonDocument::fromJson(payload)["iss"].toString() == m_issuer;
}

void FakeBackendStore::setDeployment(const QString& deploymentId, const QString& issuer) {
    m_deploymentId = deploymentId;
    m_issuer = deploymentId.isEmpty() ? QString() : issuer;
}

QString FakeBackendStore::nextId(const QString& prefix) {
    return QString("%1-%2").arg(prefix).arg(++m_idCounter + 1000);
}

int FakeBackendStore::indexOf(const QString& collection, const QString& id) const {
    const QJsonArray items = m_collections.value(collection);
    for (int i = 0; i < items.size(); ++i) {
        if (items.at(i).toObject()["id"].toString() == id)
            return i;
    }
    return -1;
}

bool FakeBackendStore::isCollection(const QString& path) const {
    if (m_collections.contains(path))
        return true;
    // Sub-collections of an existing item, such as a new pipeline's nodes.
    const QString parent = path.section('/', 0, -2);
    return kSubCollections.contains(path.section('/', -1)) &&
           indexOf(parent.section('/', 0, -2), parent.section('/', -1)) >= 0;
}

FakeBackendStore::Response FakeBackendStore::json(int status, const QJsonValue& value) {
    const QJsonDocument doc =
        value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject());
    return {status, doc.toJson(QJsonDocument::Compact), "application/json"};
}

FakeBackendStore::Response FakeBackendStore::notFound() {
    return json(404, QJsonObject{{"error", "not found"}});
}

// The items overlapping [from, to) of the query, or all of them without one.
// An item without an end time is still going on.
QJsonArray FakeBackendStore::inRange(const QJsonArray& items, const QHash<QString, QString>& query,
                                     const QString& startKey, const QString& endKey) {
    const QDateTime from = QDateTime::fromString(query.value("from"), Qt::ISODateWithMs);
    const QDateTime to = QDateTime::fromString(query.value("to"), Qt::ISODateWithMs);
    QJsonArray out;
    for (const QJsonValue& v : resolveTimes(items).toArray()) {
        const QJsonObject o = v.toObject();
        const QDateTime start = QDateTime::fromString(o[startKey].toString(), Qt::ISODateWithMs);
        const QDateTime end = o[endKey].isString()
                                  ? QDateTime::fromString(o[endKey].toString(), Qt::ISODateWithMs)
                                  : QDateTime::currentDateTimeUtc();
        const bool point = startKey == endKey;
        if (from.isValid() && (point ? start < from : end <= from))
            continue;
        if (to.isValid() && start >= to)
            continue;
        out.append(o);
    }
    return out;
}

QJsonValue FakeBackendStore::resolveTimes(const QJsonValue& value) {
    if (value.isArray()) {
        QJsonArray out;
        for (const auto& v : value.toArray())
            out.append(resolveTimes(v));
        return out;
    }
    if (value.isObject()) {
        QJsonObject out;
        const QJsonObject obj = value.toObject();
        for (auto it = obj.begin(); it != obj.end(); ++it)
            out.insert(resolveTimes(it.key()).toString(), resolveTimes(it.value()));
        return out;
    }
    if (!value.isString())
        return value;
    static const QRegularExpression token(R"(\{\{(now|date)([+-]\d+)?\}\})");
    QString text = value.toString();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QRegularExpressionMatch match;
    while ((match = token.match(text)).hasMatch()) {
        const qint64 offset = match.captured(2).toLongLong();
        const QString replacement =
            match.captured(1) == "now"
                ? rfc3339(now.addSecs(offset))
                : QDateTime::currentDateTime().date().addDays(offset).toString(Qt::ISODate);
        text.replace(match.capturedStart(), match.capturedLength(), replacement);
    }
    return text;
}
