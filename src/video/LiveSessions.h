// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QList>
#include <QObject>
#include <functional>
#include <memory>

class BackendClient;
class LiveLease;
class LiveLink;
class LiveSession;

// The live sessions of one site, shared by every tile of the app that shows
// one of its cameras: a tile leases a mid on the first session with a free
// one, and a new session is opened only when all are taken. It belongs to
// the site's BackendClient, and goes with it.
class LiveSessions : public QObject {
    Q_OBJECT
  public:
    // The sessions of client's site, made on first use. Null without a client.
    static LiveSessions* of(BackendClient* client);
    // A mid for one tile on client's site; null without a client.
    static std::unique_ptr<LiveLease> lease(BackendClient* client);

    std::unique_ptr<LiveLease> lease();
    // The sessions that take tiles, oldest first.
    QList<LiveSession*> sessions() const { return m_sessions; }

    // For tests: the links new sessions use, the mids they offer, how long a
    // connected session with no tiles waits for new ones, and how long an
    // open one waits for a ctl message or video, and for a ctl message alone,
    // before it fails.
    using LinkFactory = std::function<std::unique_ptr<LiveLink>()>;
    static void setLinkFactory(LinkFactory factory);
    void setMidsPerSession(int mids) { m_mids = mids; }
    void setIdleTimeout(int ms) { m_idleTimeoutMs = ms; }
    void setSilenceTimeouts(int anyMs, int ctlMs) {
        m_silenceTimeoutMs = anyMs;
        m_ctlSilenceTimeoutMs = ctlMs;
    }

  private:
    explicit LiveSessions(BackendClient* client);

    BackendClient* m_client;
    QList<LiveSession*> m_sessions;
    int m_mids;
    int m_idleTimeoutMs;
    int m_silenceTimeoutMs;
    int m_ctlSilenceTimeoutMs;
};
