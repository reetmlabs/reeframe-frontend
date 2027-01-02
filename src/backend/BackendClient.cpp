// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "BackendClient.h"
#include "TlsPin.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QRestReply>
#include <algorithm>

// Scales 1:1 with total site/node count (one BackendClient each) and runs for
// the app's entire lifetime, so this is kept lighter than the codebase's other
// (bounded, foreground) poll timers rather than copying their interval.
constexpr int kHealthPollIntervalMs = 5000;
// A backend that accepts the connection but hangs mid-restart must still
// count as down, rather than leaving the poll pending forever.
constexpr int kHealthTimeoutMs = 3000;
// Health checks in a row without a reply after which the connections are dropped.
constexpr int kHealthTimeoutsBeforeReconnect = 2;

QString BackendClient::failureMessage(QRestReply& reply) {
    if (reply.httpStatus() == 0)
        return reply.errorString();
    const auto doc = reply.readJson();
    const QString message =
        doc && doc->isObject() ? doc->object().value("error").toString() : QString{};
    return message.isEmpty() ? QStringLiteral("HTTP %1").arg(reply.httpStatus()) : message;
}

BackendClient::BackendClient(const QString& nodeId, const QUrl& baseUrl, QObject* parent)
    : QObject(parent), m_nodeId(nodeId) {
    QString base = baseUrl.toString();
    if (base.endsWith('/'))
        base.chop(1);
    m_baseUrl = QUrl(base);

    // HTTPS replies are held to the pinned certificate.
    TlsPin::guard(&m_nam, [this] { return m_pinnedFingerprint; }, [this] { return m_requiresPin; },
                  [this](TlsPin::Outcome outcome, const QString& seen) {
                      const QString trust = outcome == TlsPin::Outcome::Match      ? QStringLiteral("trusted")
                                            : outcome == TlsPin::Outcome::Unpinned ? QStringLiteral("unknown")
                                                                                   : QStringLiteral("changed");
                      if (trust == m_trust && seen == m_serverFingerprint)
                          return;
                      m_trust = trust;
                      m_serverFingerprint = seen;
                      emit trustChanged();
                  });

    m_expiryTimer.setSingleShot(true);
    connect(&m_expiryTimer, &QTimer::timeout, this, &BackendClient::refreshAccessToken);
    connect(this, &BackendClient::sessionChanged, this, &BackendClient::fetchPermissions);

    // Always running, not just while unhealthy: the same timer must catch an
    // Online-to-Error mid-session drop, not only an Error-to-Online recovery.
    m_healthPollTimer.setInterval(kHealthPollIntervalMs);
    connect(&m_healthPollTimer, &QTimer::timeout, this, &BackendClient::pollHealthSilently);
    m_healthPollTimer.start();

    // The restream login belongs to the backend, so one fetch per session is
    // enough; signing out forgets it.
    connect(this, &BackendClient::sessionChanged, this, [this] {
        if (!hasSession()) {
            m_restreamCredentialsKnown = false;
            setRestreamCredentials({}, {});
        } else if (!m_restreamCredentialsKnown) {
            fetchRestreamCredentials();
        }
    });
}

void BackendClient::setPinnedFingerprint(const QString& fingerprint) {
    if (m_pinnedFingerprint == fingerprint)
        return;
    m_pinnedFingerprint = fingerprint;
    emit trustChanged();
}

bool BackendClient::trustBlocked() const {
    return m_trust == QLatin1String("unknown") || m_trust == QLatin1String("changed");
}

QString BackendClient::trustTitle() const {
    if (m_trust == QLatin1String("unknown"))
        return tr("Check the server's certificate");
    if (m_trust == QLatin1String("changed"))
        return tr("The server's certificate changed");
    return {};
}

QString BackendClient::trustText() const {
    if (m_trust == QLatin1String("unknown"))
        return unknownServerText();
    if (m_trust == QLatin1String("changed"))
        return changedServerText();
    return {};
}

QString BackendClient::unknownServerText() {
    return tr("Compare this fingerprint with the one the server printed when it was installed. "
              "To show it again on the server, run "
              "\"sudo -u reeframe sh -c 'cd /var/lib/reeframe && vms-daemon fingerprint'\" "
              "for the package, or \"docker exec reeframe vms-daemon fingerprint\" for Docker. "
              "Trust the server only if they are the same.");
}

QString BackendClient::changedServerText() {
    return tr("The server shows another certificate than the one you trusted, so Reeframe "
              "doesn't connect: someone may be in between. If the certificate was replaced on "
              "purpose, remove the server in Sites and add it again.");
}

void BackendClient::trustServer() {
    if (m_trust != QLatin1String("unknown") || m_serverFingerprint.isEmpty()
        || !m_pinnedFingerprint.isEmpty())
        return;
    setPinnedFingerprint(m_serverFingerprint);
    emit pinned(m_pinnedFingerprint);
    checkHealth();
}

void BackendClient::checkHealth() {
    setStatus(Status::Connecting);
    pollHealthSilently();
}

void BackendClient::pollHealthSilently() {
    sendRequest(
        "GET", "/health", {}, this, [this](QRestReply& reply) { handleHealthReply(reply); },
        kHealthTimeoutMs);
}

void BackendClient::handleHealthReply(QRestReply& reply) {
    if (reply.isSuccess()) {
        const auto doc = reply.readJson();
        const QString version = doc ? doc->object().value("version").toString() : QString{};
        if (version != m_version) {
            m_version = version;
            emit versionChanged();
        }
        m_healthTimeouts = 0;
        setStatus(Status::Online);
    } else {
        if (reply.error() == QNetworkReply::OperationCanceledError || reply.error() == QNetworkReply::TimeoutError)
            ++m_healthTimeouts;
        else
            m_healthTimeouts = 0;
        // After a network move the open HTTP/2 connection is dead without knowing it, so requests on it wait
        // forever: it's dropped and they're cancelled, so retries from their callbacks go over a new one.
        if (m_healthTimeouts >= kHealthTimeoutsBeforeReconnect) {
            m_healthTimeouts = 0;
            QList<QPointer<QNetworkReply>> pending;
            for (QNetworkReply* r : m_nam.findChildren<QNetworkReply*>())
                if (r->isRunning())
                    pending.append(r);
            m_nam.clearConnectionCache();
            for (const QPointer<QNetworkReply>& r : std::as_const(pending))
                if (r && r->isRunning())
                    r->abort();
        }
        setStatus(Status::Error);
    }
}

void BackendClient::get(const QString& path, QObject* ctx, ReplyCallback cb) {
    sendRequest("GET", path, {}, ctx, std::move(cb));
}

void BackendClient::post(const QString& path, const QJsonDocument& body, QObject* ctx,
                         ReplyCallback cb) {
    sendRequest("POST", path, body, ctx, std::move(cb));
}

void BackendClient::put(const QString& path, const QJsonDocument& body, QObject* ctx,
                        ReplyCallback cb) {
    sendRequest("PUT", path, body, ctx, std::move(cb));
}

void BackendClient::patch(const QString& path, const QJsonDocument& body, QObject* ctx,
                          ReplyCallback cb) {
    sendRequest("PATCH", path, body, ctx, std::move(cb));
}

void BackendClient::del(const QString& path, QObject* ctx, ReplyCallback cb) {
    sendRequest("DELETE", path, {}, ctx, std::move(cb));
}

QUrl BackendClient::resolve(const QString& url) const {
    if (url.startsWith(QLatin1Char('/')) && !m_baseUrl.path().isEmpty() &&
        m_baseUrl.path() != QLatin1String("/") && !url.startsWith(m_baseUrl.path()))
        return QUrl(m_baseUrl.toString() + url);
    return m_baseUrl.resolved(QUrl(url));
}

void BackendClient::sendRaw(const QByteArray& verb, const QString& url, const QByteArray& body,
                            const QByteArray& contentType, QObject* ctx, ReplyCallback cb) {
    QNetworkRequest req(resolve(url));
    if (!contentType.isEmpty()) {
        req.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
        req.setRawHeader("Accept", contentType);
    }
    if (!m_accessToken.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + m_accessToken.toUtf8());
    if (verb == "DELETE")
        m_rest.deleteResource(req, ctx, std::move(cb));
    else if (verb == "PATCH")
        m_rest.patch(req, body, ctx, std::move(cb));
    else
        m_rest.post(req, body, ctx, std::move(cb));
}

void BackendClient::sendRequest(const QByteArray& verb, const QString& path,
                                const QJsonDocument& body, QObject* ctx, ReplyCallback cb,
                                int transferTimeoutMs) {
    QNetworkRequest req(QUrl(m_baseUrl.toString() + path));
    if (transferTimeoutMs > 0)
        req.setTransferTimeout(transferTimeoutMs);
    req.setRawHeader("Accept", "application/json");
    if (!m_accessToken.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + m_accessToken.toUtf8());

    // /auth/* routes aren't behind AuthMiddleware, so a 401 from one of them
    // means bad credentials, not an expired token. Never treat those as a
    // reason to refresh (refreshAccessToken() itself posts to /auth/refresh,
    // which would otherwise recurse into itself on a failure).
    const bool isAuthRoute = path.startsWith(QLatin1String("/auth/"));
    // /health answers without checking the token, so its replies say nothing
    // about whether the backend accepts it.
    const bool checksToken = !isAuthRoute && path != QLatin1String("/health");
    ReplyCallback wrapped = [this, checksToken, cb, sentToken = m_accessToken](QRestReply& reply) {
        if (checksToken) {
            if (reply.httpStatus() == 401) {
                handleUnauthorized(sentToken);
            } else if (reply.isSuccess() && !sentToken.isEmpty() && sentToken == m_accessToken) {
                m_tokenUnconfirmed = false;
                setTokenRejected(false);
            }
        }
        cb(reply);
    };

    if (verb == "GET")
        m_rest.get(req, ctx, std::move(wrapped));
    else if (verb == "POST")
        m_rest.post(req, body, ctx, std::move(wrapped));
    else if (verb == "DELETE")
        m_rest.deleteResource(req, ctx, std::move(wrapped));
    else if (verb == "PUT")
        m_rest.put(req, body, ctx, std::move(wrapped));
    else // PATCH
        m_rest.patch(req, body, ctx, std::move(wrapped));
}

void BackendClient::handleUnauthorized(const QString& sentToken) {
    if (m_refreshToken.isEmpty() && !m_coordinatorTokenProvider)
        return;
    // Sent with a token that has since been replaced. Whoever refetches on
    // sessionChanged() will try the new one.
    if (sentToken != m_accessToken)
        return;
    if (m_tokenUnconfirmed && !m_accessToken.isEmpty()) {
        setTokenRejected(true);
        return;
    }
    refreshAccessToken();
}

void BackendClient::setFreshAccessToken(const QString& accessToken) {
    m_accessToken = accessToken;
    m_accessTokenExpiresAt = decodeJwtExpiry(accessToken);
    m_tokenUnconfirmed = true;
    scheduleExpiryRefresh();
}

void BackendClient::setTokenRejected(bool rejected) {
    if (m_tokenRejected == rejected)
        return;
    m_tokenRejected = rejected;
    emit tokenRejectedChanged();
}

void BackendClient::restoreSession(const QString& username, const QString& accessToken,
                                   const QString& refreshToken) {
    m_username = username;
    m_accessToken = accessToken;
    m_refreshToken = refreshToken;
    m_accessTokenExpiresAt = decodeJwtExpiry(accessToken);
    scheduleExpiryRefresh();
    emit sessionChanged();
}

QString BackendClient::setupTokenText() {
    return tr("This server is new. It creates its first user only with the setup token it printed "
              "when it was installed, and keeps in a file in its data folder until it is used.");
}

void BackendClient::signIn(const QString& username, const QString& password,
                           const QString& setupToken) {
    QJsonObject body;
    body["username"] = username;
    body["password"] = password;
    const QJsonDocument loginDoc(body);
    const QString token = setupToken.trimmed();
    if (!token.isEmpty())
        body["setup_token"] = token;

    post("/auth/setup", QJsonDocument(body), this, [this, loginDoc, token](QRestReply& reply) {
        if (reply.isSuccess()) {
            if (std::exchange(m_setupTokenNeeded, false))
                emit setupTokenNeededChanged();
            applySessionFromAuthResponse(reply);
            return;
        }
        const int status = reply.httpStatus();
        // No answer at all: nothing to learn about setup.
        if (status == 0 || status >= 500) {
            emit signInFailed(failureMessage(reply));
            return;
        }
        if (status != 409 && !token.isEmpty()) {
            emit signInFailed(tr("The server didn't accept the setup token: %1").arg(failureMessage(reply)));
            return;
        }
        // Set up already (409), or setup was refused for want of a token,
        // which a server that has its users may answer too: sign in with
        // what the user typed.
        const bool tokenMayBeNeeded = status != 409;
        post("/auth/login", loginDoc, this, [this, tokenMayBeNeeded](QRestReply& loginReply) {
            if (loginReply.isSuccess()) {
                applySessionFromAuthResponse(loginReply);
                return;
            }
            if (tokenMayBeNeeded && !m_setupTokenNeeded) {
                m_setupTokenNeeded = true;
                emit setupTokenNeededChanged();
            }
            emit signInFailed(failureMessage(loginReply));
        });
    });
}

void BackendClient::requestCoordinatorToken() {
    if (m_coordinatorTokenProvider)
        refreshAccessToken();
}

void BackendClient::refreshAccessToken() {
    if (m_coordinatorTokenProvider) {
        // Already in flight. Whoever's waiting sees the result via
        // sessionChanged()/refreshFailed() same as this caller would.
        if (m_refreshInFlight)
            return;
        m_refreshInFlight = true;
        // The coordinator token provider's network call is guarded by
        // SiteManager's ctx, not this client, so a raw [this] capture would
        // fire on a freed BackendClient if a site-list rebuild destroys it
        // mid-flight. QPointer guards against that.
        QPointer<BackendClient> guard(this);
        m_coordinatorTokenProvider([this, guard](bool ok, const QString& accessToken,
                                                 const QString& username, const QString& role) {
            if (!guard)
                return;
            m_refreshInFlight = false;
            if (!ok) {
                emit refreshFailed(QStringLiteral("coordinator token request failed"));
                clearSession();
                return;
            }
            m_username = username;
            m_role = role;
            setFreshAccessToken(accessToken);
            emit sessionChanged();
        });
        return;
    }

    if (m_refreshToken.isEmpty()) {
        emit refreshFailed(QStringLiteral("no refresh token available"));
        return;
    }
    // Already refreshing. Whoever's waiting on that call will see the
    // result via sessionChanged()/refreshFailed() same as this caller
    // would, so there's nothing more to do here.
    if (m_refreshInFlight)
        return;
    m_refreshInFlight = true;

    QJsonObject body;
    body["refresh_token"] = m_refreshToken;

    post("/auth/refresh", QJsonDocument(body), this, [this](QRestReply& reply) {
        m_refreshInFlight = false;
        if (!reply.isSuccess()) {
            emit refreshFailed(failureMessage(reply));
            clearSession();
            return;
        }
        const auto doc = reply.readJson();
        if (!doc || !doc->isObject()) {
            emit refreshFailed(QStringLiteral("malformed refresh response"));
            clearSession();
            return;
        }
        setFreshAccessToken(doc->object().value("access_token").toString());
        emit sessionChanged();
    });
}

void BackendClient::logout() {
    // Tell the backend first, so the sign-out is logged. The request already
    // carries the token, so the session can be dropped at once.
    if (!m_accessToken.isEmpty())
        post(QStringLiteral("/auth/logout"), QJsonDocument(), this, [](QRestReply&) {});
    clearSession();
}

void BackendClient::fetchPermissions() {
    if (m_accessToken.isEmpty()) {
        m_permissionsToken.clear();
        setPermissions({}, false);
        return;
    }
    if (m_accessToken == m_permissionsToken)
        return;
    m_permissionsToken = m_accessToken;
    get(QStringLiteral("/auth/me"), this, [this, sent = m_accessToken](QRestReply& reply) {
        if (sent != m_accessToken)
            return;
        const auto doc = reply.isSuccess() ? reply.readJson() : std::nullopt;
        const QJsonObject me = doc && doc->isObject() ? doc->object() : QJsonObject();
        if (!me.contains(QLatin1String("permissions"))) {
            // An older backend, or a failed request: hide nothing.
            setPermissions({}, false);
            return;
        }
        QStringList permissions;
        for (const QJsonValue& p : me.value(QLatin1String("permissions")).toArray())
            permissions << p.toString();
        setPermissions(permissions, true);
        if (m_role.isEmpty() && me.contains(QLatin1String("role"))) {
            m_role = me.value(QLatin1String("role")).toString();
            if (m_username.isEmpty())
                m_username = me.value(QLatin1String("username")).toString();
            emit sessionChanged();
        }
    });
}

void BackendClient::setPermissions(const QStringList& permissions, bool known) {
    if (permissions == m_permissions && known == m_permissionsKnown)
        return;
    m_permissions = permissions;
    m_permissionsKnown = known;
    emit permissionsChanged();
}

void BackendClient::applySessionFromAuthResponse(QRestReply& reply) {
    const auto doc = reply.readJson();
    if (!doc || !doc->isObject()) {
        emit signInFailed(QStringLiteral("malformed auth response"));
        return;
    }
    const auto obj = doc->object();
    const auto userObj = obj["user"].toObject();
    m_refreshToken = obj["refresh_token"].toString();
    m_username = userObj.value("username").toString();
    m_role = userObj.value("role").toString();
    setFreshAccessToken(obj["access_token"].toString());
    emit sessionChanged();
}

void BackendClient::clearSession() {
    m_username.clear();
    m_role.clear();
    m_accessToken.clear();
    m_refreshToken.clear();
    m_accessTokenExpiresAt = 0;
    m_tokenUnconfirmed = false;
    m_expiryTimer.stop();
    setTokenRejected(false);
    emit sessionChanged();
}

void BackendClient::scheduleExpiryRefresh() {
    if (m_accessTokenExpiresAt <= 0) {
        m_expiryTimer.stop();
        return;
    }
    // Refresh a bit ahead of actual expiry so an in-flight request doesn't
    // race the token going stale. Clamped so a malformed/hostile `exp` far
    // in the future can't overflow QTimer's int-milliseconds range.
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    qint64 delaySecs = (m_accessTokenExpiresAt - nowSecs) - 60;
    delaySecs = std::clamp<qint64>(delaySecs, 5, 24 * 60 * 60);
    m_expiryTimer.start(int(delaySecs * 1000));
}

qint64 BackendClient::decodeJwtExpiry(const QString& jwt) {
    const auto parts = jwt.split('.');
    if (parts.size() != 3)
        return 0;
    const QByteArray payload = QByteArray::fromBase64(
        parts.at(1).toUtf8(), QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    const auto doc = QJsonDocument::fromJson(payload);
    if (!doc.isObject())
        return 0;
    return static_cast<qint64>(doc.object().value("exp").toDouble());
}

void BackendClient::setStatus(Status s) {
    if (m_status == s)
        return;
    m_status = s;
    emit statusChanged();
    // A backend coming back Online may have been restarted with a config that
    // accepts our tokens, so a rejected session gets one more try.
    if (s == Status::Online && m_tokenRejected)
        refreshAccessToken();
    // Covers a backend that was down when the session began.
    if (s == Status::Online && hasSession() && !m_restreamCredentialsKnown)
        fetchRestreamCredentials();
}

void BackendClient::fetchRestreamCredentials() {
    get("/restream/credentials", this, [this](QRestReply& reply) {
        if (reply.httpStatus() == 404) {
            m_restreamCredentialsKnown = true;
            setRestreamCredentials({}, {});
            return;
        }
        if (!reply.isSuccess())
            return;
        const auto doc = reply.readJson();
        const QJsonObject obj = doc ? doc->object() : QJsonObject{};
        const QString username = obj.value("username").toString();
        const QString password = obj.value("password").toString();
        if (username.isEmpty())
            return;
        m_restreamCredentialsKnown = true;
        setRestreamCredentials(username, password);
    });
}

void BackendClient::setRestreamCredentials(const QString& username, const QString& password) {
    if (username == m_restreamUsername && password == m_restreamPassword)
        return;
    m_restreamUsername = username;
    m_restreamPassword = password;
    emit restreamCredentialsChanged();
}
