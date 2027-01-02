// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveSessions.h"
#include "BackendClient.h"
#include "LiveLink.h"
#include "LiveSession.h"
#include "LiveViewLogging.h"

namespace {

LiveSessions::LinkFactory& linkFactory() {
    static LiveSessions::LinkFactory factory;
    return factory;
}

} // namespace

LiveSessions::LiveSessions(BackendClient* client)
    : QObject(client), m_client(client), m_mids(LiveSession::kMaxMids),
      m_idleTimeoutMs(LiveSession::kIdleTimeoutMs),
      m_silenceTimeoutMs(LiveSession::kSilenceTimeoutMs),
      m_ctlSilenceTimeoutMs(LiveSession::kCtlSilenceTimeoutMs) {}

LiveSessions* LiveSessions::of(BackendClient* client) {
    if (!client)
        return nullptr;
    if (auto* found = client->findChild<LiveSessions*>(QString(), Qt::FindDirectChildrenOnly))
        return found;
    return new LiveSessions(client);
}

std::unique_ptr<LiveLease> LiveSessions::lease(BackendClient* client) {
    LiveSessions* sessions = of(client);
    return sessions ? sessions->lease() : nullptr;
}

void LiveSessions::setLinkFactory(LinkFactory factory) {
    linkFactory() = std::move(factory);
}

std::unique_ptr<LiveLease> LiveSessions::lease() {
    for (LiveSession* session : std::as_const(m_sessions))
        if (auto lease = session->lease())
            return lease;
    auto link = linkFactory() ? linkFactory()() : std::make_unique<RtcLiveLink>();
    auto* session = new LiveSession(m_client, std::move(link), m_mids, this);
    session->setIdleTimeout(m_idleTimeoutMs);
    session->setSilenceTimeouts(m_silenceTimeoutMs, m_ctlSilenceTimeoutMs);
    m_sessions.append(session);
    qCDebug(lcLiveView) << "live session opened, now" << m_sessions.size() << "for the site";
    connect(session, &LiveSession::ended, this, [this, session] {
        m_sessions.removeOne(session);
        session->deleteLater();
    });
    return session->lease();
}
