// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "CoordinatorClient.h"
#include <QDateTime>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QRestReply>
#include <algorithm>
#include <utility>

// reply.errorString() is transport-level only (empty for an ordinary non-2xx
// reply, e.g. a 401 from bad credentials). The real reason lives in the
// JSON body's "error" field.
static QString describeFailure(QRestReply& reply) {
    const auto doc = reply.readJson();
    const QString message =
        doc && doc->isObject() ? doc->object().value("error").toString() : QString{};
    return QStringLiteral("HTTP %1%2")
        .arg(reply.httpStatus())
        .arg(message.isEmpty() ? QString{} : QStringLiteral(" - ") + message);
}

// A dead endpoint must not hold a request for minutes before failover.
constexpr int kRequestTimeoutMs = 10000;

CoordinatorClient::CoordinatorClient(const QUrl& baseUrl, QObject* parent) : QObject(parent) {
    QString base = baseUrl.toString();
    if (base.endsWith('/'))
        base.chop(1);
    m_baseUrl = QUrl(base);
    m_endpoints = {base};

    m_expiryTimer.setSingleShot(true);
    connect(&m_expiryTimer, &QTimer::timeout, this, &CoordinatorClient::refreshAccessToken);
}

void CoordinatorClient::get(const QString& path, QObject* ctx, ReplyCallback cb) {
    sendRequest("GET", path, {}, ctx, std::move(cb));
}

void CoordinatorClient::post(const QString& path, const QJsonDocument& body, QObject* ctx,
                             ReplyCallback cb) {
    sendRequest("POST", path, body, ctx, std::move(cb));
}

void CoordinatorClient::setEndpoints(const QStringList& urls) {
    m_endpoints.clear();
    for (QString url : urls) {
        while (url.endsWith('/'))
            url.chop(1);
        if (!url.isEmpty() && !m_endpoints.contains(url))
            m_endpoints.append(url);
    }
    if (!m_endpoints.isEmpty() && !m_endpoints.contains(currentEndpoint())) {
        m_baseUrl = QUrl(m_endpoints.first());
        emit endpointChanged();
    }
}

void CoordinatorClient::startAt(int index) {
    if (index < 0 || index >= m_endpoints.size() || m_endpoints.at(index) == currentEndpoint())
        return;
    m_baseUrl = QUrl(m_endpoints.at(index));
    emit endpointChanged();
}

void CoordinatorClient::sendRequest(const QByteArray& verb, const QString& path,
                                    const QJsonDocument& body, QObject* ctx, ReplyCallback cb,
                                    int attempt, bool retried) {
    // /login and /refresh aren't gated by RequireUser, so a 401 from one of
    // them means bad credentials, not an expired token.
    const bool isAuthRoute = path == QLatin1String("/login") || path == QLatin1String("/refresh") ||
                             path == QLatin1String("/logout");
    // A request waits for a refresh in flight, and refreshes first when the
    // access token expires within a minute.
    if (!isAuthRoute && !retried && attempt == 0 &&
        (m_refreshInFlight || accessTokenDueForRefresh())) {
        refreshThen(ctx, [this, verb, path, body, ctx, cb](bool) {
            sendRequest(verb, path, body, ctx, cb, 0, true);
        });
        return;
    }

    QNetworkRequest req(QUrl(m_baseUrl.toString() + path));
    req.setRawHeader("Accept", "application/json");
    req.setTransferTimeout(kRequestTimeoutMs);
    if (!m_accessToken.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + m_accessToken.toUtf8());

    const QString sentTo = currentEndpoint();
    const QString sentToken = m_accessToken;
    ReplyCallback wrapped = [this, isAuthRoute, cb, verb, path, body, ctx, attempt, retried,
                             sentTo, sentToken](QRestReply& reply) {
        // Not reached at all (no HTTP answer): try the next endpoint of the
        // deployment, once each, with the same session.
        if (reply.httpStatus() == 0 && attempt + 1 < m_endpoints.size()) {
            if (currentEndpoint() == sentTo) {
                const int i = m_endpoints.indexOf(sentTo);
                m_baseUrl = QUrl(m_endpoints.at((i + 1) % m_endpoints.size()));
                emit endpointChanged();
            }
            sendRequest(verb, path, body, ctx, cb, attempt + 1, retried);
            return;
        }
        // An expired access token: refresh (or wait for the refresh in
        // flight) and repeat the request once. A token renewed since this
        // request was sent needs no new refresh.
        if (!isAuthRoute && !retried && reply.httpStatus() == 401 && !m_refreshToken.isEmpty()) {
            if (m_accessToken != sentToken && !m_refreshInFlight) {
                sendRequest(verb, path, body, ctx, cb, 0, true);
                return;
            }
            refreshThen(ctx, [this, verb, path, body, ctx, cb](bool) {
                sendRequest(verb, path, body, ctx, cb, 0, true);
            });
            return;
        }
        cb(reply);
    };

    if (verb == "GET")
        m_rest.get(req, ctx, std::move(wrapped));
    else
        m_rest.post(req, body, ctx, std::move(wrapped));
}

void CoordinatorClient::restoreSession(const QString& username, const QString& accessToken,
                                       const QString& refreshToken) {
    m_username = username;
    m_accessToken = accessToken;
    m_refreshToken = refreshToken;
    m_accessTokenExpiresAt = decodeJwtExpiry(accessToken);
    scheduleExpiryRefresh();
    emit sessionChanged();
}

void CoordinatorClient::signIn(const QString& username, const QString& password) {
    QJsonObject body;
    body["username"] = username;
    body["password"] = password;

    post("/login", QJsonDocument(body), this, [this, username](QRestReply& reply) {
        if (!reply.isSuccess()) {
            emit signInFailed(describeFailure(reply));
            return;
        }
        const auto doc = reply.readJson();
        if (!doc || !doc->isObject()) {
            emit signInFailed(QStringLiteral("malformed login response"));
            return;
        }
        const auto obj = doc->object();
        m_username = username;
        takeTokens(obj);
        emit sessionChanged();
    });
}

void CoordinatorClient::refreshAccessToken() { refreshThen(nullptr, {}); }

void CoordinatorClient::refreshThen(QObject* ctx, RefreshDone done) {
    if (done)
        m_refreshWaiters.append({QPointer<QObject>(ctx), ctx != nullptr, std::move(done)});
    if (m_refreshToken.isEmpty()) {
        emit refreshFailed(QStringLiteral("no refresh token available"));
        finishRefresh(false);
        return;
    }
    // One refresh at a time: two with the same rotated token more than 10 s
    // apart end the sign-in. Later callers wait for this one's result.
    if (m_refreshInFlight)
        return;
    m_refreshInFlight = true;

    QJsonObject body;
    body["refresh_token"] = m_refreshToken;

    post("/refresh", QJsonDocument(body), this, [this](QRestReply& reply) {
        m_refreshInFlight = false;
        const bool signOutAll = std::exchange(m_signOutAllAfterRefresh, false);
        if (!reply.isSuccess()) {
            emit refreshFailed(describeFailure(reply));
            if (signOutAll)
                emit signOutAllDevicesFailed(tr("The session had already ended. Sign in again "
                                                "to sign out on all devices."));
            clearSession();
            finishRefresh(false);
            return;
        }
        const auto doc = reply.readJson();
        if (!doc || !doc->isObject()) {
            emit refreshFailed(QStringLiteral("malformed refresh response"));
            if (signOutAll)
                emit signOutAllDevicesFailed(QStringLiteral("malformed refresh response"));
            clearSession();
            finishRefresh(false);
            return;
        }
        // The Coordinator rotates the refresh token on every refresh: the
        // old one stops working 10 s after this answer. sessionChanged has
        // CoordinatorManager store both tokens in one write before anything
        // uses the new access token.
        takeTokens(doc->object());
        emit sessionChanged();
        finishRefresh(true);
        if (signOutAll)
            postLogoutAll(true);
    });
}

void CoordinatorClient::finishRefresh(bool ok) {
    const auto waiters = std::exchange(m_refreshWaiters, {});
    for (const RefreshWaiter& w : waiters)
        if (!w.guarded || w.ctx)
            w.done(ok);
}

bool CoordinatorClient::accessTokenDueForRefresh() const {
    return !m_refreshToken.isEmpty() && m_accessTokenExpiresAt > 0 &&
           m_accessTokenExpiresAt <= QDateTime::currentSecsSinceEpoch() + 60;
}

void CoordinatorClient::logout() {
    // Only this app forgets its tokens: the Coordinator's POST /logout would
    // sign out every device of the user (see signOutAllDevices).
    clearSession();
}

void CoordinatorClient::signOutAllDevices() {
    if (m_accessToken.isEmpty()) {
        emit signOutAllDevicesFailed(tr("Not signed in."));
        return;
    }
    // /logout needs a valid access token: refresh an expired one first.
    const bool expired = m_accessTokenExpiresAt > 0 &&
                         m_accessTokenExpiresAt <= QDateTime::currentSecsSinceEpoch() + 5;
    if (expired && !m_refreshToken.isEmpty()) {
        m_signOutAllAfterRefresh = true;
        refreshAccessToken();
        return;
    }
    postLogoutAll(false);
}

void CoordinatorClient::postLogoutAll(bool refreshed) {
    post("/logout", {}, this, [this, refreshed](QRestReply& reply) {
        if (reply.isSuccess()) {
            clearSession();
            emit signedOutAllDevices();
            return;
        }
        // A token that expired without an expiry claim: refresh once, retry.
        if (reply.httpStatus() == 401 && !refreshed && !m_refreshToken.isEmpty()) {
            m_signOutAllAfterRefresh = true;
            refreshAccessToken();
            return;
        }
        emit signOutAllDevicesFailed(describeFailure(reply));
    });
}

void CoordinatorClient::takeTokens(const QJsonObject& obj) {
    m_accessToken = obj.value("access_token").toString();
    // A Coordinator without rotation leaves refresh_token out of a refresh
    // answer: the token in hand stays valid then.
    const QString refresh = obj.value("refresh_token").toString();
    if (!refresh.isEmpty())
        m_refreshToken = refresh;
    m_accessTokenExpiresAt = decodeJwtExpiry(m_accessToken);
    const qint64 expiresIn = qint64(obj.value("expires_in").toDouble());
    if (m_accessTokenExpiresAt <= 0 && expiresIn > 0)
        m_accessTokenExpiresAt = QDateTime::currentSecsSinceEpoch() + expiresIn;
    scheduleExpiryRefresh();
}

void CoordinatorClient::clearSession() {
    m_username.clear();
    m_accessToken.clear();
    m_refreshToken.clear();
    m_accessTokenExpiresAt = 0;
    m_expiryTimer.stop();
    emit sessionChanged();
}

void CoordinatorClient::scheduleExpiryRefresh() {
    if (m_accessTokenExpiresAt <= 0) {
        m_expiryTimer.stop();
        return;
    }
    const qint64 nowSecs = QDateTime::currentSecsSinceEpoch();
    qint64 delaySecs = (m_accessTokenExpiresAt - nowSecs) - 60;
    delaySecs = std::clamp<qint64>(delaySecs, 5, 24 * 60 * 60);
    m_expiryTimer.start(int(delaySecs * 1000));
}

qint64 CoordinatorClient::decodeJwtExpiry(const QString& jwt) {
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
