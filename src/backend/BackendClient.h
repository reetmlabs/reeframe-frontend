// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QObject>
#include <QRestAccessManager>
#include "LiveTransport.h"
#include <QTimer>
#include <QUrl>
#include <functional>

class QRestReply;

class BackendClient : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString nodeId READ nodeId CONSTANT)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString version READ version NOTIFY versionChanged)
    Q_PROPERTY(bool hasSession READ hasSession NOTIFY sessionChanged)
    Q_PROPERTY(QString username READ username NOTIFY sessionChanged)
    Q_PROPERTY(QString role READ role NOTIFY sessionChanged)
    // What the signed-in user may do, from GET /auth/me. Until it is known
    // (or against a backend without /auth/me) permissionsKnown is false and
    // nothing is hidden: the backend still refuses what isn't allowed.
    Q_PROPERTY(QStringList permissions READ permissions NOTIFY permissionsChanged)
    Q_PROPERTY(bool permissionsKnown READ permissionsKnown NOTIFY permissionsChanged)
    // True when the backend answered 401 to a token that was just issued, so
    // fetching another one would only be rejected again.
    Q_PROPERTY(bool tokenRejected READ tokenRejected NOTIFY tokenRejectedChanged)
    // True while this backend's RTSP restream has credentials, which its
    // restream URLs never carry.
    Q_PROPERTY(bool hasRestreamCredentials READ hasRestreamCredentials NOTIFY
                   restreamCredentialsChanged)
    // HTTPS only: "trusted" while the server shows the pinned certificate,
    // "unknown" while nothing is pinned yet, "changed" when it shows another
    // one; "" for plain HTTP or before any connection. Nothing is sent to a
    // server that isn't trusted.
    Q_PROPERTY(QString trust READ trust NOTIFY trustChanged)
    // The fingerprint the server showed last, and the pinned one.
    Q_PROPERTY(QString serverFingerprint READ serverFingerprint NOTIFY trustChanged)
    Q_PROPERTY(QString pinnedFingerprint READ pinnedFingerprint NOTIFY trustChanged)
    // True while trust is "unknown" or "changed": the user has to look
    // before anything else works. The title and text say why.
    Q_PROPERTY(bool trustBlocked READ trustBlocked NOTIFY trustChanged)
    // A new server refused to create its first user without the setup
    // token it printed when it was installed: sign in again with it.
    Q_PROPERTY(bool setupTokenNeeded READ setupTokenNeeded NOTIFY setupTokenNeededChanged)
    Q_PROPERTY(QString setupTokenText READ setupTokenText CONSTANT)
    Q_PROPERTY(QString trustTitle READ trustTitle NOTIFY trustChanged)
    Q_PROPERTY(QString trustText READ trustText NOTIFY trustChanged)
  public:
    enum class Status { Disconnected, Connecting, Online, Error };
    Q_ENUM(Status)

    using ReplyCallback = std::function<void(QRestReply&)>;

    // ok/accessToken/username/role: the shape a Coordinator token request
    // resolves with, mirroring applySessionFromAuthResponse()'s fields.
    using SessionResultCallback = std::function<void(bool ok, const QString& accessToken,
                                                     const QString& username, const QString& role)>;
    using CoordinatorTokenProvider = std::function<void(SessionResultCallback)>;

    explicit BackendClient(const QString& nodeId, const QUrl& baseUrl, QObject* parent = nullptr);

    // A message for a failed request that a user can read: the backend's own
    // {"error": "..."} text, else the HTTP status, else the network error.
    static QString failureMessage(QRestReply& reply);

    QString nodeId() const { return m_nodeId; }
    // For callers building requests directly instead of via get()/post()/
    // etc., e.g. AuthenticatedRecordingDevice's raw ranged GETs.
    QUrl baseUrl() const { return m_baseUrl; }
    Status status() const { return m_status; }
    QString version() const { return m_version; }

    bool hasSession() const { return !m_accessToken.isEmpty(); }

    QString trust() const { return m_trust; }
    QString serverFingerprint() const { return m_serverFingerprint; }
    QString pinnedFingerprint() const { return m_pinnedFingerprint; }
    bool trustBlocked() const;
    QString trustTitle() const;
    QString trustText() const;
    // What to show for a server not trusted yet, and for one whose
    // certificate changed.
    static QString unknownServerText();
    static QString changedServerText();
    void setPinnedFingerprint(const QString& fingerprint);
    // A site added directly is held to its pin; a Coordinator's sites get
    // Qt's usual certificate checks. On by default.
    void setRequiresPin(bool requires) { m_requiresPin = requires; }
    bool requiresPin() const { return m_requiresPin; }

    // The site's "Live video" setting (see LiveTransport), set by SiteManager.
    LiveTransport::Mode liveVideo() const { return m_liveVideo; }
    void setLiveVideo(LiveTransport::Mode mode) { m_liveVideo = mode; }
    // Pins the fingerprint the server just showed, while nothing is pinned,
    // and connects again. A changed certificate is never pinned over.
    Q_INVOKABLE void trustServer();
    QString username() const { return m_username; }
    // From the sign-in answer, or from /auth/me for a restored session.
    // Display only: access decisions use permissions(), never the role name.
    QString role() const { return m_role; }
    bool tokenRejected() const { return m_tokenRejected; }
    QStringList permissions() const { return m_permissions; }
    bool permissionsKnown() const { return m_permissionsKnown; }
    // True when the permission is granted, or while permissions are unknown.
    Q_INVOKABLE bool allows(const QString& permission) const {
        return !m_permissionsKnown || m_permissions.contains(permission);
    }
    bool hasRestreamCredentials() const { return !m_restreamUsername.isEmpty(); }
    // The restream login, for the video player only. Deliberately not exposed
    // to QML, so the password never reaches the UI.
    QString restreamUsername() const { return m_restreamUsername; }
    QString restreamPassword() const { return m_restreamPassword; }
    Q_INVOKABLE QString accessToken() const { return m_accessToken; }
    Q_INVOKABLE QString refreshToken() const { return m_refreshToken; }
    // Unix seconds decoded from the access token's own `exp` claim, or 0 if
    // there's no session. Test/tooling access to scheduleExpiryRefresh()'s
    // input, same reasoning as accessToken()/refreshToken() above.
    Q_INVOKABLE qint64 accessTokenExpiresAt() const { return m_accessTokenExpiresAt; }

    Q_INVOKABLE void checkHealth();

    // Test-only: sets Status directly, as if a poll had just completed, so a
    // QML test can simulate a background health check without a real server
    // or waiting on the real poll interval. Same convention as
    // restoreSession() below.
    Q_INVOKABLE void setStatusForTest(Status s) { setStatus(s); }

    // Test-only: runs one background health poll now instead of waiting for
    // the poll timer. Unlike checkHealth(), it doesn't pass through Connecting.
    Q_INVOKABLE void pollHealthForTest() { pollHealthSilently(); }

    // ctx is the lifetime guard: the callback is never invoked after ctx is destroyed.
    void get(const QString& path, QObject* ctx, ReplyCallback cb);
    void post(const QString& path, const QJsonDocument& body, QObject* ctx, ReplyCallback cb);
    void put(const QString& path, const QJsonDocument& body, QObject* ctx, ReplyCallback cb);
    void patch(const QString& path, const QJsonDocument& body, QObject* ctx, ReplyCallback cb);
    void del(const QString& path, QObject* ctx, ReplyCallback cb);
    // Sends body as contentType to url, a path under the base URL or an
    // address relative to it, with the session's token and over the same
    // pinned connection as every other call. For the live session's SDP exchange.
    void sendRaw(const QByteArray& verb, const QString& url, const QByteArray& body,
                 const QByteArray& contentType, QObject* ctx, ReplyCallback cb);
    // url resolved against the base URL: a path is appended to it, an
    // address like "/live/sessions/1" replaces its path.
    QUrl resolve(const QString& url) const;

    // Restores a session persisted from a previous run (see SiteManager).
    // No network call, just local state. Also usable directly from QML
    // tests to simulate a successful sign-in without a real backend.
    Q_INVOKABLE void restoreSession(const QString& username, const QString& accessToken,
                                    const QString& refreshToken);

    // Signs in against this node. Tries POST /auth/setup first (only
    // succeeds if no user exists yet); on a 409, falls back to POST
    // /auth/login with the same credentials.
    // On a new server this creates the first user, with setupToken when
    // given; otherwise it signs in.
    Q_INVOKABLE void signIn(const QString& username, const QString& password,
                            const QString& setupToken = {});
    bool setupTokenNeeded() const { return m_setupTokenNeeded; }
    static QString setupTokenText();

    // Wires this client to fetch its session from a Coordinator instead of
    // this node's own /auth/login|refresh. Set only for a Coordinator site.
    void setCoordinatorTokenProvider(CoordinatorTokenProvider provider) {
        m_coordinatorTokenProvider = std::move(provider);
    }

    // Requests a session via the provider set above. A site-scoped token
    // has no separate refresh token, so calling this again is how it
    // refreshes. No-op if no provider is set.
    Q_INVOKABLE void requestCoordinatorToken();

    // Exchanges the stored refresh token for a new access token (or, if a
    // CoordinatorTokenProvider is set, re-requests a session through it
    // instead). A no-op if a refresh is already in flight. Clears the
    // session on failure rather than leaving it in a stale state.
    Q_INVOKABLE void refreshAccessToken();

    Q_INVOKABLE void logout();

    // Fetches GET /restream/credentials. A 404 means the restream needs no
    // login, as on backends before reeflow; other failures keep what is known.
    Q_INVOKABLE void fetchRestreamCredentials();

  signals:
    void statusChanged();
    void versionChanged();
    void sessionChanged();
    void signInFailed(const QString& message);
    void setupTokenNeededChanged();
    void refreshFailed(const QString& message);
    void tokenRejectedChanged();
    void restreamCredentialsChanged();
    void trustChanged();
    // trustServer() pinned a fingerprint, to keep with the site.
    void pinned(const QString& fingerprint);
    void permissionsChanged();

  private:
    // transferTimeoutMs of 0 leaves the request without a timeout.
    void sendRequest(const QByteArray& verb, const QString& path, const QJsonDocument& body,
                     QObject* ctx, ReplyCallback cb, int transferTimeoutMs = 0);
    void handleHealthReply(QRestReply& reply);
    // Re-checks /health on a timer without the Connecting flicker checkHealth()
    // shows, so Status can recover to Online (BE came up after the FE did) or
    // drop to Error (BE died mid-session) on its own, with no manual Retry.
    void pollHealthSilently();
    void setStatus(Status s);
    void applySessionFromAuthResponse(QRestReply& reply);
    // Stores a token that was just issued and hasn't been accepted by the
    // backend yet.
    void setFreshAccessToken(const QString& accessToken);
    void handleUnauthorized(const QString& sentToken);
    void setTokenRejected(bool rejected);
    void clearSession();
    void fetchPermissions();
    void setPermissions(const QStringList& permissions, bool known);
    void setRestreamCredentials(const QString& username, const QString& password);

    // Schedules refreshAccessToken() to run shortly before
    // m_accessTokenExpiresAt, decoded from the access token's own `exp`
    // claim. The auth responses themselves don't carry an expiry field,
    // so the token is the only source of truth for it.
    void scheduleExpiryRefresh();
    static qint64 decodeJwtExpiry(const QString& jwt);

    QString m_nodeId;
    QUrl m_baseUrl;
    QNetworkAccessManager m_nam;
    QRestAccessManager m_rest{&m_nam};
    Status m_status{Status::Disconnected};
    QString m_version;
    QString m_username;
    QString m_role;
    QStringList m_permissions;
    bool m_permissionsKnown = false;
    // The token permissions were last fetched with.
    QString m_permissionsToken;
    QString m_accessToken;
    QString m_refreshToken;
    qint64 m_accessTokenExpiresAt = 0;
    bool m_refreshInFlight = false;
    // Whether the current token was just issued and no protected route has
    // accepted it yet. A 401 then means the backend won't take any token
    // from this source, not that the token went stale.
    bool m_tokenUnconfirmed = false;
    bool m_tokenRejected = false;
    QTimer m_expiryTimer;
    QTimer m_healthPollTimer;
    // Health checks in a row that got no reply in time.
    int m_healthTimeouts = 0;
    CoordinatorTokenProvider m_coordinatorTokenProvider;
    QString m_trust;
    QString m_serverFingerprint;
    QString m_pinnedFingerprint;
    bool m_requiresPin = true;
    LiveTransport::Mode m_liveVideo = LiveTransport::Mode::WebRtc;
    bool m_setupTokenNeeded = false;
    QString m_restreamUsername;
    QString m_restreamPassword;
    // Whether the backend has answered the credentials request since the
    // session began, either with credentials or with a 404.
    bool m_restreamCredentialsKnown = false;
};
