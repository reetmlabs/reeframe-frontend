// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "LivePackets.h"
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <atomic>
#include <map>
#include <memory>

class BackendClient;
namespace rtc {
class DataChannel;
class PeerConnection;
class Track;
} // namespace rtc

// The media connection under a LiveSession: one peer connection to a site's
// live sessions API with receive-only video lines and the "ctl" DataChannel.
// LiveSession drives it; the unit tests use a fake one.
//
// Signals arrive on the thread that owns the link, and none come after close().
class LiveLink : public QObject {
    Q_OBJECT
  public:
    using QObject::QObject;

    // Offers one receive-only video line per mid to client's site.
    virtual void open(BackendClient* client, const QStringList& mids) = 0;
    // Sends a ctl message; dropped while ctl isn't open.
    virtual void send(const QByteArray& message) = 0;
    // mid's video goes to packets from now on; null drops it.
    virtual void setOutlet(const QString& mid, std::shared_ptr<LivePackets> packets) = 0;
    // Ends the connection and tells the server.
    virtual void close() = 0;
    // Milliseconds since the last video packet came on any line, or -1 before the first.
    virtual qint64 msSinceMedia() const { return -1; }

  signals:
    // The media connection is up.
    void connected();
    void ctlOpened();
    void ctlMessage(const QByteArray& message);
    // The offer was refused, or the connection failed or closed. notOffered
    // is set when the site has no live sessions API (404, 405 or 501), as
    // backends before 0.4.2 answer.
    void failed(const QString& message, bool notOffered);
};

// A LiveLink over libdatachannel: POST /live/sessions with the SDP offer,
// through the site's BackendClient (so over its pinned HTTPS connection with
// its sign-in), and DELETE of the answer's Location at the end. The DTLS
// fingerprint in the answer is the one the media connection is held to.
//
// Each video line offers H.264 and H.265 and has its own track; the answer
// names each line's SSRC, by which libdatachannel hands a track its packets.
class RtcLiveLink final : public LiveLink {
    Q_OBJECT
  public:
    explicit RtcLiveLink(QObject* parent = nullptr);
    ~RtcLiveLink() override;

    void open(BackendClient* client, const QStringList& mids) override;
    void send(const QByteArray& message) override;
    void setOutlet(const QString& mid, std::shared_ptr<LivePackets> packets) override;
    void close() override;
    qint64 msSinceMedia() const override;

  private:
    void sendOffer(const QString& sdp);
    void takeAnswer(const QString& sdp, const QString& location);
    void fail(const QString& message, bool notOffered = false);

    struct Guard;
    struct Outlet;
    std::shared_ptr<Guard> m_guard;
    std::shared_ptr<rtc::PeerConnection> m_peer;
    std::map<QString, std::shared_ptr<rtc::Track>> m_tracks;
    std::map<QString, std::shared_ptr<Outlet>> m_outlets;
    std::shared_ptr<rtc::DataChannel> m_ctl;
    // Steady clock milliseconds of the last video packet, written on libdatachannel's threads.
    std::shared_ptr<std::atomic<qint64>> m_mediaAt = std::make_shared<std::atomic<qint64>>(-1);
    QPointer<BackendClient> m_client;
    QString m_location;
};
