// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveSession.h"
#include "BackendClient.h"
#include "LiveCtl.h"
#include "LiveViewLogging.h"
#include <QMap>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRestReply>
#include <QUrl>
#include <map>
#include <mutex>
#include <rtc/rtc.hpp>

// Lets libdatachannel's threads reach the session only while it listens:
// stop() and the destructor clear it under the lock, and a call posted
// while it was set is dropped with the session if that goes first.
struct LiveSession::Guard {
    std::mutex mutex;
    LiveSession* session = nullptr;

    // Runs f(session) on the session's thread.
    template <typename F> void post(F f) {
        std::lock_guard lock(mutex);
        if (session)
            QMetaObject::invokeMethod(
                session, [f = std::move(f), s = session] { f(s); }, Qt::QueuedConnection);
    }
    void clear() {
        std::lock_guard lock(mutex);
        session = nullptr;
    }
};

LiveSession::LiveSession(QObject* parent) : QObject(parent) {
    // The backend ends a session whose client goes quiet.
    m_ping.setInterval(1000);
    connect(&m_ping, &QTimer::timeout, this, [this] { send(LiveCtl::ping(++m_lastId)); });
}

BackendClient* LiveSession::client() const {
    return m_client;
}

LiveSession::~LiveSession() {
    stop();
}

LiveSession::Stream LiveSession::streamFor(const QString& restreamUrl) {
    const QStringList parts = QUrl(restreamUrl).path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
    Stream stream;
    stream.camera = parts.value(0);
    stream.quality = parts.value(1) == QLatin1String("sub") ? QStringLiteral("sub") : QStringLiteral("main");
    static const QRegularExpression simpleUuid(QStringLiteral("^[0-9a-fA-F]{32}$"));
    if (simpleUuid.match(stream.camera).hasMatch()) {
        const QString& c = stream.camera;
        stream.camera = c.mid(0, 8) + u'-' + c.mid(8, 4) + u'-' + c.mid(12, 4) + u'-' + c.mid(16, 4) +
                        u'-' + c.mid(20);
    }
    return stream;
}

namespace {

// Hands each RTP packet to the depacketizer of its payload type, and drops
// packets of other types. An answer may list H.264 and H.265 both and send
// either, so the codec is only known from the packets. RTCP passes on.
class CodecSwitch final : public rtc::MediaHandler {
  public:
    explicit CodecSwitch(const QMap<int, LivePackets::Codec>& codecs) {
        for (auto it = codecs.begin(); it != codecs.end(); ++it) {
            if (it.value() == LivePackets::Codec::H265)
                m_depacketizers[it.key()] = std::make_shared<rtc::H265RtpDepacketizer>(
                    rtc::NalUnit::Separator::LongStartSequence);
            else
                m_depacketizers[it.key()] = std::make_shared<rtc::H264RtpDepacketizer>(
                    rtc::NalUnit::Separator::LongStartSequence);
        }
    }
    void incoming(rtc::message_vector& messages, const rtc::message_callback& send) override {
        rtc::message_vector out;
        for (rtc::message_ptr& m : messages) {
            if (!m)
                continue;
            if (m->type == rtc::Message::Control) {
                out.push_back(std::move(m));
                continue;
            }
            if (m->size() < 2)
                continue;
            const auto it = m_depacketizers.find(std::to_integer<int>(m->at(1)) & 0x7f);
            if (it == m_depacketizers.end())
                continue;
            rtc::message_vector one{std::move(m)};
            it->second->incomingChain(one, send);
            for (rtc::message_ptr& frame : one)
                out.push_back(std::move(frame));
        }
        messages.swap(out);
    }

  private:
    std::map<int, std::shared_ptr<rtc::MediaHandler>> m_depacketizers;
};

} // namespace

QMap<int, LivePackets::Codec> LiveSession::answerCodecs(const QString& sdp) {
    QMap<int, LivePackets::Codec> codecs;
    bool inVideo = false;
    for (const QString& line : sdp.split(QRegularExpression(QStringLiteral("\r?\n")))) {
        if (line.startsWith(QLatin1String("m="))) {
            inVideo = line.startsWith(QLatin1String("m=video "));
            continue;
        }
        if (!inVideo || !line.startsWith(QLatin1String("a=rtpmap:")))
            continue;
        // a=rtpmap:<type> <encoding>/<clock rate>
        bool ok = false;
        const int type = line.section(QLatin1Char(' '), 0, 0).mid(9).toInt(&ok);
        const QString encoding = line.section(QLatin1Char(' '), 1).section(QLatin1Char('/'), 0, 0);
        if (!ok || type < 0 || type > 127)
            continue;
        if (encoding.compare(QLatin1String("H264"), Qt::CaseInsensitive) == 0)
            codecs.insert(type, LivePackets::Codec::H264);
        else if (encoding.compare(QLatin1String("H265"), Qt::CaseInsensitive) == 0)
            codecs.insert(type, LivePackets::Codec::H265);
    }
    return codecs;
}

void LiveSession::start(BackendClient* client, const Stream& stream,
                        std::shared_ptr<LivePackets> packets) {
    stop();
    m_client = client;
    m_stream = stream;
    m_packets = std::move(packets);
    m_guard = std::make_shared<Guard>();
    m_guard->session = this;
    if (!client) {
        fail(QStringLiteral("webrtc: the stream's site isn't known"));
        return;
    }

    try {
        rtc::Configuration config;
        // The offer is made below, once everything is in it: a DataChannel
        // would otherwise start one on its own, before the callbacks are set.
        config.disableAutoNegotiation = true;
        m_peer = std::make_shared<rtc::PeerConnection>(config);

        rtc::Description::Video video(kMid, rtc::Description::Direction::RecvOnly);
        video.addH264Codec(96);
        video.addH265Codec(97);
        // One video track: libdatachannel hands it every RTP packet, so the
        // answer needn't name its SSRC.
        m_video = m_peer->addTrack(video);

        std::weak_ptr<Guard> guard = m_guard;
        // Opened by the client, in band, ordered and reliable, as the
        // backend wants; it must exist before the offer is made.
        m_ctl = m_peer->createDataChannel(LiveCtl::kLabel);
        m_ctl->onOpen([guard] {
            if (auto g = guard.lock())
                g->post([](LiveSession* s) { s->ctlOpened(); });
        });
        m_ctl->onMessage([guard](rtc::message_variant data) {
            auto g = guard.lock();
            if (!g || !std::holds_alternative<std::string>(data))
                return;
            const QByteArray text = QByteArray::fromStdString(std::get<std::string>(data));
            g->post([text](LiveSession* s) { s->ctlMessage(text); });
        });

        std::weak_ptr<rtc::PeerConnection> weakPeer = m_peer;
        m_peer->onStateChange([guard](rtc::PeerConnection::State state) {
            auto g = guard.lock();
            if (!g)
                return;
            if (state == rtc::PeerConnection::State::Connected)
                g->post([](LiveSession* s) { emit s->connected(); });
            else if (state == rtc::PeerConnection::State::Failed ||
                     state == rtc::PeerConnection::State::Disconnected ||
                     state == rtc::PeerConnection::State::Closed)
                g->post([](LiveSession* s) { s->fail(QStringLiteral("webrtc: the connection ended")); });
        });
        // The whole offer goes at once, with every local candidate in it:
        // the backend takes no candidates later.
        m_peer->onGatheringStateChange([guard, weakPeer](rtc::PeerConnection::GatheringState state) {
            auto g = guard.lock();
            auto peer = weakPeer.lock();
            if (!g || !peer || state != rtc::PeerConnection::GatheringState::Complete)
                return;
            const auto description = peer->localDescription();
            if (!description)
                return;
            const QString sdp = QString::fromStdString(std::string(*description));
            g->post([sdp](LiveSession* s) { s->sendOffer(sdp); });
        });
        m_peer->setLocalDescription(rtc::Description::Type::Offer);
    } catch (const std::exception& e) {
        fail(QStringLiteral("webrtc: %1").arg(QString::fromUtf8(e.what())));
    }
}

void LiveSession::sendOffer(const QString& sdp) {
    if (!m_client || !m_peer)
        return;
    qCDebug(lcLiveView) << "live session offer for" << m_stream.camera << m_stream.quality;
    // A reply to the offer of a session stopped since is dropped, and the
    // session the server made for it is ended.
    std::weak_ptr<Guard> guard = m_guard;
    QPointer<BackendClient> client = m_client;
    m_client->sendRaw("POST", QString::fromLatin1(kPath), sdp.toUtf8(), "application/sdp", this,
                      [this, guard, client](QRestReply& reply) {
                          const auto g = guard.lock();
                          if (!g || g != m_guard || !m_peer) {
                              const QByteArray stale = reply.networkReply()->rawHeader("Location");
                              if (reply.httpStatus() == 201 && !stale.isEmpty() && client)
                                  client->sendRaw("DELETE", QString::fromUtf8(stale), {}, {}, client,
                                                  [](QRestReply&) {});
                              return;
                          }
                          const int status = reply.httpStatus();
                          if (status != 201 && status != 200) {
                              QString message = status ? QStringLiteral("webrtc: the server answered %1").arg(status)
                                                       : QStringLiteral("webrtc: %1").arg(reply.errorString());
                              // Such as too_many_sessions, when the site plays all it may.
                              const auto body = reply.readJson();
                              const QString code = body ? body->object().value("code").toString() : QString();
                              if (!code.isEmpty())
                                  message += QStringLiteral(" (%1)").arg(code);
                              fail(message, status == 404 || status == 405 || status == 501);
                              return;
                          }
                          const QByteArray location =
                              reply.networkReply()->rawHeader("Location");
                          takeAnswer(QString::fromUtf8(reply.readBody()),
                                     QString::fromUtf8(location));
                      });
}

void LiveSession::takeAnswer(const QString& sdp, const QString& location) {
    qCDebug(lcLiveView).noquote() << "live session" << location << "answer:\n" << sdp;
    m_location = location;
    const QMap<int, LivePackets::Codec> codecs = answerCodecs(sdp);
    if (codecs.isEmpty()) {
        fail(QStringLiteral("webrtc: the answer has no H.264 or H.265 video"));
        return;
    }
    try {
        // Receiver reports. The last handler of a chain sees incoming
        // packets first.
        auto chain = std::make_shared<CodecSwitch>(codecs);
        chain->addToChain(std::make_shared<rtc::RtcpReceivingSession>());
        m_video->setMediaHandler(chain);
        std::weak_ptr<LivePackets> packets = m_packets;
        m_video->onFrame([packets, codecs](rtc::binary data, rtc::FrameInfo info) {
            if (auto p = packets.lock())
                p->push(QByteArray(reinterpret_cast<const char*>(data.data()), qsizetype(data.size())),
                        codecs.value(info.payloadType, LivePackets::Codec::None));
        });
        m_peer->setRemoteDescription(rtc::Description(sdp.toStdString(), rtc::Description::Type::Answer));
    } catch (const std::exception& e) {
        fail(QStringLiteral("webrtc: %1").arg(QString::fromUtf8(e.what())));
    }
}

void LiveSession::ctlOpened() {
    m_startId = ++m_lastId;
    send(LiveCtl::liveStart(m_startId, m_stream.camera, QString::fromLatin1(kMid), m_stream.quality));
    m_ping.start();
}

void LiveSession::ctlMessage(const QByteArray& data) {
    const LiveCtl::Reply reply = LiveCtl::read(data);
    if (reply.type == QLatin1String("quality.state")) {
        qCDebug(lcLiveView).noquote() << "live session plays" << reply.actual << "for" << m_stream.quality
                                      << reply.reason;
        emit playing(reply.actual);
        return;
    }
    if (reply.type != QLatin1String("error") && reply.type != QLatin1String("unsupported"))
        return;
    qCDebug(lcLiveView) << "live session ctl" << reply.type << reply.code << reply.message;
    // Only the camera's start matters: a refused quality change keeps what plays.
    if (reply.id.toInt() == m_startId)
        fail(QStringLiteral("webrtc: %1").arg(reply.message.isEmpty() ? reply.code : reply.message));
}

void LiveSession::send(const QByteArray& message) {
    try {
        if (m_ctl && m_ctl->isOpen())
            m_ctl->send(message.toStdString());
    } catch (const std::exception& e) {
        qCDebug(lcLiveView) << "live session ctl send failed:" << e.what();
    }
}

void LiveSession::setQuality(const QString& quality) {
    if (!running() || quality == m_stream.quality)
        return;
    m_stream.quality = quality;
    send(LiveCtl::qualitySet(++m_lastId, QString::fromLatin1(kMid), quality));
}

void LiveSession::fail(const QString& message, bool notOffered) {
    const bool wasRunning = m_guard != nullptr;
    stop();
    if (wasRunning) {
        qCDebug(lcLiveView) << "live session failed:" << m_stream.camera << "-" << message;
        emit failed(message, notOffered);
    }
}

void LiveSession::stop() {
    if (m_guard) {
        m_guard->clear();
        m_guard.reset();
    }
    // The server keeps the session until told, or until it times out.
    if (!m_location.isEmpty() && m_client)
        m_client->sendRaw("DELETE", m_location, {}, {}, m_client, [](QRestReply&) {});
    m_location.clear();
    m_ping.stop();
    m_startId = 0;
    if (m_ctl) {
        m_ctl->resetCallbacks();
        m_ctl.reset();
    }
    if (m_peer) {
        auto peer = std::move(m_peer);
        peer->resetCallbacks();
        peer->close();
    }
    m_video.reset();
    if (m_packets) {
        m_packets->close(QStringLiteral("webrtc: stopped"));
        m_packets.reset();
    }
}
