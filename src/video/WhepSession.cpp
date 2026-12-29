// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "WhepSession.h"
#include "BackendClient.h"
#include "LiveViewLogging.h"
#include <QMap>
#include <QRegularExpression>
#include <QRestReply>
#include <QUrl>
#include <map>
#include <mutex>
#include <rtc/rtc.hpp>

// Lets libdatachannel's threads reach the session only while it listens:
// stop() and the destructor clear it under the lock, and a call posted
// while it was set is dropped with the session if that goes first.
struct WhepSession::Guard {
    std::mutex mutex;
    WhepSession* session = nullptr;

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

WhepSession::WhepSession(QObject* parent) : QObject(parent) {}

WhepSession::~WhepSession() {
    stop();
}

QString WhepSession::pathFor(const QString& restreamUrl) {
    QString name = QUrl(restreamUrl).path();
    while (name.startsWith(QLatin1Char('/')))
        name.remove(0, 1);
    return QStringLiteral("/whep/") + name;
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

QMap<int, LivePackets::Codec> WhepSession::answerCodecs(const QString& sdp) {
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

void WhepSession::start(BackendClient* client, const QString& path,
                        std::shared_ptr<LivePackets> packets) {
    stop();
    m_client = client;
    m_path = path;
    m_packets = std::move(packets);
    m_guard = std::make_shared<Guard>();
    m_guard->session = this;
    if (!client) {
        fail(QStringLiteral("webrtc: the stream's site isn't known"));
        return;
    }

    try {
        rtc::Configuration config;
        m_peer = std::make_shared<rtc::PeerConnection>(config);

        rtc::Description::Video video("video", rtc::Description::Direction::RecvOnly);
        video.addH264Codec(96);
        video.addH265Codec(97);
        // Video only. With one track libdatachannel hands it every packet;
        // with more it routes by the a=ssrc lines of the answer, which WHEP
        // servers often leave out.
        m_video = m_peer->addTrack(video);

        std::weak_ptr<Guard> guard = m_guard;
        std::weak_ptr<rtc::PeerConnection> weakPeer = m_peer;
        m_peer->onStateChange([guard](rtc::PeerConnection::State state) {
            auto g = guard.lock();
            if (!g)
                return;
            if (state == rtc::PeerConnection::State::Connected)
                g->post([](WhepSession* s) { emit s->connected(); });
            else if (state == rtc::PeerConnection::State::Failed ||
                     state == rtc::PeerConnection::State::Disconnected ||
                     state == rtc::PeerConnection::State::Closed)
                g->post([](WhepSession* s) { s->fail(QStringLiteral("webrtc: the connection ended")); });
        });
        // The whole offer goes at once, with every local candidate in it.
        m_peer->onGatheringStateChange([guard, weakPeer](rtc::PeerConnection::GatheringState state) {
            auto g = guard.lock();
            auto peer = weakPeer.lock();
            if (!g || !peer || state != rtc::PeerConnection::GatheringState::Complete)
                return;
            const auto description = peer->localDescription();
            if (!description)
                return;
            const QString sdp = QString::fromStdString(std::string(*description));
            g->post([sdp](WhepSession* s) { s->sendOffer(sdp); });
        });
        m_peer->setLocalDescription(rtc::Description::Type::Offer);
    } catch (const std::exception& e) {
        fail(QStringLiteral("webrtc: %1").arg(QString::fromUtf8(e.what())));
    }
}

void WhepSession::sendOffer(const QString& sdp) {
    if (!m_client || !m_peer)
        return;
    qCDebug(lcLiveView) << "whep offer to" << m_path;
    m_client->sendRaw("POST", m_path, sdp.toUtf8(), "application/sdp", this,
                      [this](QRestReply& reply) {
                          if (!m_peer)
                              return;
                          const int status = reply.httpStatus();
                          if (status != 201 && status != 200) {
                              fail(status ? QStringLiteral("webrtc: the server answered %1").arg(status)
                                          : QStringLiteral("webrtc: %1").arg(reply.errorString()),
                                   status == 404 || status == 405 || status == 501);
                              return;
                          }
                          const QByteArray location =
                              reply.networkReply()->rawHeader("Location");
                          takeAnswer(QString::fromUtf8(reply.readBody()),
                                     QString::fromUtf8(location));
                      });
}

void WhepSession::takeAnswer(const QString& sdp, const QString& location) {
    m_location = location;
    const QMap<int, LivePackets::Codec> codecs = answerCodecs(sdp);
    if (codecs.isEmpty()) {
        fail(QStringLiteral("webrtc: the answer has no H.264 or H.265 video"));
        return;
    }
    try {
        // Receiver reports, and the keyframe request when the decoder needs
        // one. The last handler of a chain sees incoming packets first.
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

void WhepSession::fail(const QString& message, bool notOffered) {
    const bool wasRunning = m_guard != nullptr;
    stop();
    if (wasRunning) {
        qCDebug(lcLiveView) << "whep failed:" << m_path << "-" << message;
        emit failed(message, notOffered);
    }
}

void WhepSession::stop() {
    if (m_guard) {
        m_guard->clear();
        m_guard.reset();
    }
    // The server keeps the session until told, or until it times out.
    if (!m_location.isEmpty() && m_client)
        m_client->sendRaw("DELETE", m_location, {}, {}, m_client, [](QRestReply&) {});
    m_location.clear();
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
