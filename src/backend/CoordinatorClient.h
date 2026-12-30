// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QRestAccessManager>
#include <QTimer>
#include <QUrl>
#include <functional>

class QRestReply;

// Talks to one Coordinator deployment's own REST API, distinct from
// BackendClient, which talks to a BE. The deployment may have several
// endpoints: requests go to the current one and, when it can't be reached,
// move on to the next, keeping the session (one deployment, one issuer). Mirrors BackendClient's shape so
// LoginView.qml (built for a BackendClient) works unmodified against this
// class too.
class CoordinatorClient : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hasSession READ hasSession NOTIFY sessionChanged)
    Q_PROPERTY(QString username READ username NOTIFY sessionChanged)
    // Why the last sign-in ended, when the Coordinator ended it (a 401 from
    // /refresh); empty after signing in or signing out here.
    Q_PROPERTY(QString endedReason READ endedReason NOTIFY sessionChanged)
  public:
    using ReplyCallback = std::function<void(QRestReply&)>;
    // ok: the access token was renewed.
    using RefreshDone = std::function<void(bool ok)>;

    explicit CoordinatorClient(const QUrl& baseUrl, QObject* parent = nullptr);

    // The deployment's endpoints. The current one stays when still listed.
    void setEndpoints(const QStringList& urls);
    QString currentEndpoint() const { return m_baseUrl.toString(); }

    bool hasSession() const { return !m_accessToken.isEmpty(); }
    QString username() const { return m_username; }
    QString endedReason() const { return m_endedReason; }
    Q_INVOKABLE QString accessToken() const { return m_accessToken; }
    Q_INVOKABLE QString refreshToken() const { return m_refreshToken; }

    // ctx is the lifetime guard: cb is never invoked after ctx is destroyed.
    void get(const QString& path, QObject* ctx, ReplyCallback cb);
    void post(const QString& path, const QJsonDocument& body, QObject* ctx, ReplyCallback cb);

    // Restores a session persisted from a previous run. No network call,
    // just local state. See BackendClient::restoreSession.
    Q_INVOKABLE void restoreSession(const QString& username, const QString& accessToken,
                                    const QString& refreshToken);

    // Signs in against this Coordinator via POST /login.
    Q_INVOKABLE void signIn(const QString& username, const QString& password);

    // Exchanges the stored refresh token for a new access token and a new
    // refresh token via POST /refresh. A 401 ends the sign-in (see
    // endedReason); no answer or a server error keeps it and tries again.
    Q_INVOKABLE void refreshAccessToken();
    // The same, and done(ok) once it finishes. Only one refresh runs at a
    // time: a call while one is in flight waits for that one's result.
    // done is not called once ctx is destroyed.
    void refreshThen(QObject* ctx, RefreshDone done);

    // Signs this app out: forgets its tokens, nothing is sent.
    Q_INVOKABLE void logout();
    // POST /logout: the Coordinator revokes every token of the user, on every
    // device. Refreshes an expired access token first. Answers
    // signedOutAllDevices (and the session ends here too) or
    // signOutAllDevicesFailed.
    Q_INVOKABLE void signOutAllDevices();
    // Where requests start: index into the endpoints, e.g. a random one at
    // each app start so clients spread over the deployment's endpoints.
    void startAt(int index);

  signals:
    void sessionChanged();
    // Requests moved to another endpoint.
    void endpointChanged();
    void signInFailed(const QString& message);
    void refreshFailed(const QString& message);
    void signedOutAllDevices();
    void signOutAllDevicesFailed(const QString& message);

  private:
    // attempt counts the endpoints tried so far for this request; retried
    // marks the one repeat after a refresh.
    void sendRequest(const QByteArray& verb, const QString& path, const QJsonDocument& body,
                     QObject* ctx, ReplyCallback cb, int attempt = 0, bool retried = false);
    // Tells every caller waiting on the refresh how it went.
    void finishRefresh(bool ok);
    // Sends POST /refresh for the refresh in flight.
    void postRefresh();
    bool accessTokenDueForRefresh() const;
    void clearSession();
    // Takes the tokens of a login or refresh answer
    // ({access_token, expires_in, refresh_token}).
    void takeTokens(const QJsonObject& obj);
    // refreshed: the token was already refreshed for this sign-out.
    void postLogoutAll(bool refreshed);
    void scheduleExpiryRefresh();
    static qint64 decodeJwtExpiry(const QString& jwt);

    QUrl m_baseUrl;
    QStringList m_endpoints;
    QString m_username;
    QString m_accessToken;
    QString m_refreshToken;
    qint64 m_accessTokenExpiresAt = 0;
    bool m_refreshInFlight = false;
    int m_refreshRetries = 0;
    QString m_endedReason;
    struct RefreshWaiter {
        QPointer<QObject> ctx;
        bool guarded;
        RefreshDone done;
    };
    QList<RefreshWaiter> m_refreshWaiters;
    bool m_signOutAllAfterRefresh = false;
    QTimer m_expiryTimer;
    QNetworkAccessManager m_nam;
    QRestAccessManager m_rest{&m_nam};
};
