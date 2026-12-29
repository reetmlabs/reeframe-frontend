// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "LivePackets.h"
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QString>
#include <memory>

class BackendClient;
namespace rtc {
class PeerConnection;
class Track;
} // namespace rtc

// Receives a camera's live video over WebRTC with WHEP (RFC 9725): sends an
// SDP offer to the site's WHEP endpoint through its BackendClient, so over
// the site's pinned HTTPS connection with its sign-in, and takes the answer.
// The DTLS fingerprint in that answer is the one the media connection is
// held to. Offers H.264 and H.265 video, receive only; its access units go
// into a LivePackets for the decoder.
//
// Signals arrive on the thread that owns the session.
class WhepSession : public QObject {
    Q_OBJECT
  public:
    explicit WhepSession(QObject* parent = nullptr);
    ~WhepSession() override;

    // Offers to the endpoint at path on client's site; packets gets the
    // video. Stops a session already running first.
    void start(BackendClient* client, const QString& path, std::shared_ptr<LivePackets> packets);
    // Ends the session: the server is told with a DELETE of the session's
    // address, and packets are closed.
    void stop();
    bool running() const { return m_peer != nullptr; }

    // The WHEP endpoint of a restream: "/whep/" and the stream's name, the
    // restream URL's path, as in "/whep/cam_1/sub".
    static QString pathFor(const QString& restreamUrl);
    // The H.264 and H.265 formats of an SDP answer's video, by RTP payload
    // type. The server may send any of them.
    static QMap<int, LivePackets::Codec> answerCodecs(const QString& sdp);

  signals:
    // The media connection is up.
    void connected();
    // The offer was refused, or the connection failed or closed. notOffered
    // is set when the site has no WHEP endpoint for the stream (404, 405 or
    // 501), as backends without WebRTC answer.
    void failed(const QString& message, bool notOffered);

  private:
    void sendOffer(const QString& sdp);
    void takeAnswer(const QString& sdp, const QString& location);
    void fail(const QString& message, bool notOffered = false);

    struct Guard;
    std::shared_ptr<Guard> m_guard;
    std::shared_ptr<rtc::PeerConnection> m_peer;
    std::shared_ptr<rtc::Track> m_video;
    std::shared_ptr<LivePackets> m_packets;
    QPointer<BackendClient> m_client;
    QString m_path;
    QString m_location;
};
