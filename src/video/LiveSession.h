// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "LivePackets.h"
#include <QElapsedTimer>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVector>
#include <memory>

class BackendClient;
class LiveLease;
class LiveLink;

// One WebRTC live session on a site, shared by many tiles: the offer has up
// to kMaxMids receive-only video lines (mids) and the "ctl" DataChannel, and
// each tile holds one mid through a LiveLease. live.start on a mid shows a
// camera there, live.start again replaces it, live.stop frees it, and
// quality.set changes its stream, all without a new offer. The backend's
// side is described in reeframe-backend-reeflow
// crates/vms-api/src/routes/live_sessions.md.
//
// Once ctl opens a ping goes every second. A session that gets neither a ctl
// message nor video for kSilenceTimeoutMs fails, as one does after a network
// move that leaves its media going to the old address, and so does one without
// a ctl message for kCtlSilenceTimeoutMs while its video still comes. A
// session whose tiles are all gone closes after the idle timeout when it
// connected, and on the next turn of the event loop when it didn't. When it
// fails, every tile on it is told together. LiveSessions keeps the sessions
// of a site.
//
// Signals arrive on the thread that owns the session.
class LiveSession : public QObject {
    Q_OBJECT
  public:
    // A camera's stream: its id as GET /cameras gives it, and "main" or "sub".
    struct Stream {
        QString camera;
        QString quality;
        bool operator==(const Stream& o) const { return camera == o.camera && quality == o.quality; }
    };

    // Opens a session with mids video lines over link, on client's site.
    LiveSession(BackendClient* client, std::unique_ptr<LiveLink> link, int mids = kMaxMids,
                QObject* parent = nullptr);
    ~LiveSession() override;

    // A free mid for one tile, or null when all are taken or the session ended.
    std::unique_ptr<LiveLease> lease();
    int used() const { return m_used; }
    int capacity() const { return int(m_slots.size()); }
    // ctl is open, so requests go out as they're made.
    bool isOpen() const { return m_open; }
    bool hasEnded() const { return m_ended; }
    BackendClient* client() const;
    // How long a connected session with no tiles waits for new ones.
    void setIdleTimeout(int ms) { m_idleTimeoutMs = ms; }
    // How long an open session waits for a ctl message or video, and for a ctl
    // message alone, before it fails.
    void setSilenceTimeouts(int anyMs, int ctlMs) {
        m_silenceTimeoutMs = anyMs;
        m_ctlSilenceTimeoutMs = ctlMs;
    }
    // Ends the session and tells the server; its tiles aren't told.
    void close();

    // The camera and quality of a restream URL. The backend names restreams
    // "/<camera id without hyphens>" for main and ".../sub" for sub; the id
    // gets its hyphens back, as live.start wants it.
    static Stream streamFor(const QString& restreamUrl);
    // The H.264 and H.265 formats of an SDP answer's video, by RTP payload
    // type. The server may send any of them.
    static QMap<int, LivePackets::Codec> answerCodecs(const QString& sdp);

    // The path sessions are opened at.
    static constexpr char kPath[] = "/live/sessions";
    // The most video lines the backend takes in one offer.
    static constexpr int kMaxMids = 16;
    static constexpr int kIdleTimeoutMs = 5000;
    static constexpr int kSilenceTimeoutMs = 6000;
    // After a network move ctl replies can lag the video by several seconds
    // of SCTP retransmission backoff.
    static constexpr int kCtlSilenceTimeoutMs = 20000;
    // Below the backend's limit of 32 ctl messages a second.
    static constexpr int kMaxMessagesPerSecond = 30;

  signals:
    // It closed or failed; it takes no more tiles.
    void ended();

  private:
    friend class LiveLease;
    struct Slot {
        LiveLease* lease = nullptr;
        Stream stream;
        std::shared_ptr<LivePackets> packets;
        // The id of the live.start in flight or answered; 0 before one went out.
        int startId = 0;
        // A camera played on the mid before, so its video may still arrive.
        bool used = false;
        // Video is dropped until the backend confirms the new camera.
        bool gated = false;
    };

    void start(LiveLease* lease, const Stream& stream, std::shared_ptr<LivePackets> packets);
    void setQuality(LiveLease* lease, const QString& quality);
    void release(LiveLease* lease);
    void sendStart(int index);
    void ctlOpened();
    void ctlMessage(const QByteArray& data);
    void linkFailed(const QString& message, bool notOffered);
    void flushStops();
    void send(const QByteArray& message);
    void flushQueue();
    void end();
    static QString midOf(int index) { return QString::number(index); }

    QPointer<BackendClient> m_client;
    std::unique_ptr<LiveLink> m_link;
    QVector<Slot> m_slots;
    QTimer m_ping;
    QTimer m_idle;
    // Messages wait here while a second's worth went out.
    QQueue<QByteArray> m_queue;
    QQueue<qint64> m_sent;
    QTimer m_pace;
    QElapsedTimer m_clock;
    // Since the last ctl message, or since ctl opened.
    QElapsedTimer m_heard;
    // Mids whose live.stop goes on the next turn.
    QSet<int> m_pendingStops;
    bool m_flushPosted = false;
    int m_idleTimeoutMs = kIdleTimeoutMs;
    int m_silenceTimeoutMs = kSilenceTimeoutMs;
    int m_ctlSilenceTimeoutMs = kCtlSilenceTimeoutMs;
    int m_used = 0;
    int m_lastId = 0;
    bool m_connected = false;
    bool m_open = false;
    bool m_ended = false;
};

// One tile's video line on a shared LiveSession, from LiveSessions::lease().
// Destroying it frees the line: live.stop, and its packets are closed.
class LiveLease : public QObject {
    Q_OBJECT
  public:
    ~LiveLease() override;

    // Shows stream on the line, its video going to packets. A camera already
    // there is replaced without a new connection, and its packets are closed.
    void start(const LiveSession::Stream& stream, std::shared_ptr<LivePackets> packets);
    // The other stream of the same camera (quality.set). The backend
    // switches at that stream's next keyframe.
    void setQuality(const QString& quality);

    QString mid() const { return m_mid; }
    LiveSession::Stream stream() const { return m_stream; }
    BackendClient* client() const;
    LiveSession* session() const { return m_session; }
    // Its session still runs.
    bool isAlive() const { return m_session != nullptr; }

  signals:
    // The session's media connection is up.
    void connected();
    // The backend plays the camera: actual is "main", "sub" or "keyframes".
    void playing(const QString& actual);
    // The camera couldn't be shown, or the session failed. notOffered is set
    // when the site has no live sessions API. dropped is set when the session
    // had been open and its connection ended, for every tile on it at once.
    void failed(const QString& message, bool notOffered, bool dropped);

  private:
    friend class LiveSession;
    LiveLease(LiveSession* session, int index);

    QPointer<LiveSession> m_session;
    QPointer<BackendClient> m_client;
    int m_index;
    QString m_mid;
    LiveSession::Stream m_stream;
};
