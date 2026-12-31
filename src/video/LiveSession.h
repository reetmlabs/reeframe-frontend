// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "LivePackets.h"
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <memory>

class BackendClient;
namespace rtc {
class DataChannel;
class PeerConnection;
class Track;
} // namespace rtc

// Receives one camera's live video over WebRTC from a site's live sessions
// API: POST /live/sessions with an SDP offer, through the site's
// BackendClient (so over its pinned HTTPS connection with its sign-in), and
// DELETE of the answer's Location at the end. The DTLS fingerprint in the
// answer is the one the media connection is held to.
//
// The offer has one receive-only video line (H.264 and H.265) and the "ctl"
// DataChannel. Once ctl opens, live.start asks for the camera on that line
// and a ping goes every second. The video's access units go into a
// LivePackets for the decoder.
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

    explicit LiveSession(QObject* parent = nullptr);
    ~LiveSession() override;

    // Opens a session on client's site for stream; packets gets the video.
    // Stops a session already running first.
    void start(BackendClient* client, const Stream& stream, std::shared_ptr<LivePackets> packets);
    // Asks for the other stream of the same camera on the running session
    // (quality.set). The backend switches at that stream's next keyframe.
    void setQuality(const QString& quality);
    // Ends the session: the server is told with a DELETE of the session's
    // address, and packets are closed.
    void stop();
    bool running() const { return m_peer != nullptr; }
    BackendClient* client() const;
    Stream stream() const { return m_stream; }

    // The camera and quality of a restream URL. The backend names restreams
    // "/<camera id without hyphens>" for main and ".../sub" for sub; the id
    // gets its hyphens back, as live.start wants it.
    static Stream streamFor(const QString& restreamUrl);
    // The H.264 and H.265 formats of an SDP answer's video, by RTP payload
    // type. The server may send any of them.
    static QMap<int, LivePackets::Codec> answerCodecs(const QString& sdp);

    // The path sessions are opened at.
    static constexpr char kPath[] = "/live/sessions";
    // The offer's one video line.
    static constexpr char kMid[] = "0";

  signals:
    // The media connection is up.
    void connected();
    // The backend plays the camera: actual is "main", "sub" or "keyframes".
    void playing(const QString& actual);
    // The offer was refused, or the connection failed or closed, or the
    // backend couldn't play the camera. notOffered is set when the site has
    // no live sessions API (404, 405 or 501), as backends before 0.4.2 answer.
    void failed(const QString& message, bool notOffered);

  private:
    void sendOffer(const QString& sdp);
    void takeAnswer(const QString& sdp, const QString& location);
    void ctlOpened();
    void ctlMessage(const QByteArray& data);
    void send(const QByteArray& message);
    void fail(const QString& message, bool notOffered = false);

    struct Guard;
    std::shared_ptr<Guard> m_guard;
    std::shared_ptr<rtc::PeerConnection> m_peer;
    std::shared_ptr<rtc::Track> m_video;
    std::shared_ptr<rtc::DataChannel> m_ctl;
    std::shared_ptr<LivePackets> m_packets;
    QPointer<BackendClient> m_client;
    Stream m_stream;
    QString m_location;
    QTimer m_ping;
    int m_lastId = 0;
    int m_startId = 0;
};
