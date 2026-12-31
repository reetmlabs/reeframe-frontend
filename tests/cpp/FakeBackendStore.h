// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QString>

// In-memory backend API for end-to-end tests, loaded from a scenario JSON
// file (see tests/e2e/scenario.json). Collections such as /cameras or
// /pipelines/p1/nodes support list, get, create, patch and delete, so what
// the app saves is what it reads back. Routes with their own behavior (auth,
// restream, recordings, export, runs) are handled before the generic ones.
// GET /__fake/requests returns every request seen so far, for assertions.
// /auth/me answers the scenario user's role and permissions; /audit/* serves
// the scenario's activity log with filters and cursor paging, retention up to
// max_retention_days, and pro_required for the Pro actions, like Community.
// /roles lists the fixed roles and refuses custom ones with pro_required;
// /system/health is built from the cameras, /system/logs from the scenario's
// logs; /events and its acknowledge routes cover every camera's events; PTZ
// commands answer 501, like the real backend today.
// With a "coordinator" section the same server also answers as a Coordinator:
// /login, /refresh, GET /me/sites, POST /sites and POST /me/sites/{id}/token.
// /refresh rotates the refresh token like the real Coordinator: a replaced one
// still answers (with the current token) for the grace time, 10 s unless
// POST /__fake/coordinator/grace {"seconds"} sets it; after that it ends the
// sign-in and answers 401. POST /__fake/coordinator/end-sign-in ends it as a
// sign-out elsewhere would. Before any login, any refresh token is taken, so a
// session the app restored from an earlier run still works.
// Like Community, sites past community_site_limit (by order) are marked
// pro_required, cannot get a token, and registering another is refused.
// GET /status (no login) answers {state, deployment_id, issuer}, and tokens
// carry the issuer, so endpoints of one deployment accept each other's
// sessions. GET /system/license answers the scenario's license (edition
// community unless set).
// Like the real backend, it answers 401 to requests without a token it issued.
class FakeBackendStore {
  public:
    struct Response {
        int status = 200;
        QByteArray body;
        QByteArray contentType = "application/json";
        // A Location header, for a created resource.
        QByteArray location = {};
    };

    // Returns false and sets error if the file can't be read or parsed.
    bool load(const QString& scenarioPath, QString* error);
    // Overrides the scenario: the deployment this endpoint reports at
    // /status (an empty id leaves deployment_id and issuer out), and the
    // edition at /system/license.
    void setDeployment(const QString& deploymentId, const QString& issuer);
    // Edition at /system/license. A Coordinator scenario on "pro" lifts its
    // Community site limit.
    void setEdition(const QString& edition) { m_license["edition"] = edition; }
    // A fresh install: no user yet, and POST /auth/setup needs token as its
    // setup_token (401 without one, 403 with another). Setup creates the
    // user it names and uses the token up.
    void setFreshInstall(const QString& token) { m_setupToken = token; }
    // Cameras added from now on have no running restream, so their list
    // entries carry no restream URLs, as on a real backend.
    void setStoppedRestreams(bool stopped) { m_stoppedRestreams = stopped; }
    // While set, restream/start answers rtsps:// URLs with this certificate
    // fingerprint, as a backend serving HTTPS does.
    void setRestreamFingerprint(const QString& fingerprint) { m_restreamFingerprint = fingerprint; }
    // Live sessions at POST /live/sessions: "none" (the default) answers
    // 404, like a backend before 0.4.2; "silent" takes the offer and answers
    // 201 with an answer that names no address, so the media connection
    // never comes up, and DELETE /live/sessions/<n> ends the session.
    void setWebRtc(const QString& mode) { m_webRtc = mode; }
    // Puts prefix before every camera name, to tell sites apart.
    void setCameraPrefix(const QString& prefix);
    // The site's recordings.timezone setting at /system/settings.
    void setTimezone(const QString& timezone);
    // The site's system time zone, `timezone` at /system/health.
    void setSystemTimezone(const QString& timezone) { m_systemTimezone = timezone; }
    // Free bytes of the recording storage at /system/health.
    void setAvailableBytes(qint64 bytes);
    // The base URL download links in export jobs point at.
    void setBaseUrl(const QString& baseUrl) { m_baseUrl = baseUrl; }

    // authorization is the request's Authorization header. Every route but
    // /health, /auth/* and /__fake/* needs a token this store issued.
    Response handle(const QByteArray& method, const QByteArray& target, const QByteArray& body,
                    const QByteArray& authorization);

  private:
    Response handleAuth(const QString& path, const QJsonObject& body);
    Response handleSignedInAuth(const QString& path);
    Response handleCoordinator(const QByteArray& method, const QStringList& parts,
                               const QJsonObject& body);
    Response coordinatorLogin(const QString& path, const QJsonObject& body);
    bool siteProRequired(int index) const;
    Response handleAudit(const QByteArray& method, const QString& path,
                         const QHash<QString, QString>& query, const QJsonObject& body);
    Response handleRoles(const QByteArray& method, const QString& path);
    Response handleUsers(const QByteArray& method, const QStringList& parts, const QJsonObject& body);
    Response handleSystem(const QString& path, const QHash<QString, QString>& query);
    Response handleEvents(const QStringList& parts, const QHash<QString, QString>& query,
                          const QJsonObject& body);
    Response forbidden(const QString& permission) const;
    // learnMoreUrl is sent only when given, as a server configured with one.
    static Response proRequired(const QString& feature, const QString& message,
                                const QString& learnMoreUrl = {});
    QStringList permissions() const { return permissionsFor(m_role); }
    static QStringList permissionsFor(const QString& role);
    void logAudit(const QString& action, const QString& label, const QString& result);
    Response handleCamera(const QByteArray& method, const QStringList& parts,
                          const QHash<QString, QString>& query, const QJsonObject& body);
    Response handleDiscovery(const QString& path, const QJsonObject& body);
    Response handlePipeline(const QByteArray& method, const QStringList& parts,
                            const QJsonObject& body);
    Response handleRecordingQueries(const QString& path, const QHash<QString, QString>& query);
    Response handleExport(const QByteArray& method, const QStringList& parts,
                          const QJsonObject& body);
    Response handleCollection(const QByteArray& method, const QString& path,
                              const QJsonObject& body);

    QString issueToken();
    QString nextId(const QString& prefix);
    // Index of the item with this id in the collection, or -1.
    int indexOf(const QString& collection, const QString& id) const;
    bool isCollection(const QString& path) const;

    static Response json(int status, const QJsonValue& value);
    static Response notFound();
    Response handleLiveSessions(const QByteArray& method, const QStringList& parts,
                                const QByteArray& offer);
    // Replaces {{now}}, {{now-SECONDS}}, {{now+SECONDS}} and {{date-DAYS}}
    // in every string, so recordings and runs stay recent.
    static QJsonValue resolveTimes(const QJsonValue& value);
    static QJsonArray inRange(const QJsonArray& items, const QHash<QString, QString>& query,
                              const QString& startKey, const QString& endKey);

    QString m_baseUrl;
    QString m_setupToken;
    QString m_webRtc = QStringLiteral("none");
    int m_liveSessions = 0;
    QString m_restreamFingerprint;
    QString m_username;
    QString m_password;
    QString m_role = QStringLiteral("admin");
    QJsonArray m_auditEvents;
    QJsonArray m_auditActions;
    int m_retentionDays = 90;
    int m_maxRetentionDays = 90;
    QJsonObject m_health;
    QJsonObject m_storage;
    QString m_systemTimezone;
    QJsonArray m_logs;
    QJsonArray m_users; // besides the signed-in user, who is user-1
    QDateTime m_startedAt = QDateTime::currentDateTimeUtc();
    QJsonArray m_settings;
    QHash<QString, QJsonArray> m_collections;
    QHash<QString, QJsonArray> m_recordings;
    QHash<QString, QJsonArray> m_dailySummaries;
    QHash<QString, QJsonArray> m_events;
    int m_newEvents = 0;
    // Per-camera retention overrides, by camera id.
    QHash<QString, QJsonObject> m_retention;
    // ONVIF devices the probe finds.
    QJsonArray m_discovery;
    QHash<QString, QJsonObject> m_runDetails;
    QHash<QString, QJsonObject> m_exportJobs;
    bool acceptsToken(const QString& token) const;
    bool m_coordinator = false;
    bool m_stoppedRestreams = false;
    QString m_deploymentId;
    QString m_issuer;
    QJsonObject m_license{{"edition", "community"}, {"valid_until", QJsonValue::Null},
                          {"features", QJsonArray{}}};
    QJsonArray m_coordinatorSites;
    // The sign-in's refresh token, and the ones it replaced with when.
    QString m_refreshToken;
    QHash<QString, qint64> m_replacedRefreshTokens;
    bool m_signInEnded = false;
    int m_refreshGraceSecs = 10;
    int m_communitySiteLimit = 2;
    QJsonArray m_requests;
    QSet<QString> m_issuedTokenSet;
    // After POST /logout, tokens from other endpoints aren't taken either.
    bool m_revokedIssuer = false;
    int m_idCounter = 0;
    int m_issuedTokens = 0;
};
