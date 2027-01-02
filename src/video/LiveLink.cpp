// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveLink.h"

#include "BackendClient.h"
#include "LiveCtl.h"
#include "LiveSession.h"
#include "LiveViewLogging.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QRestReply>
#include <chrono>
#include <mutex>
#include <rtc/rtc.hpp>

// Lets libdatachannel's threads reach the link only while it listens:
// close() and the destructor clear it under the lock, and a call posted
// while it was set is dropped with the link if that goes first.
struct RtcLiveLink::Guard {
    std::mutex mutex;
    RtcLiveLink* link = nullptr;

    // Runs f(link) on the link's thread.
    template <typename F> void post(F f) {
        std::lock_guard lock(mutex);
        if (link)
            QMetaObject::invokeMethod(
                link, [f = std::move(f), l = link] { f(l); }, Qt::QueuedConnection);
    }
    void clear() {
        std::lock_guard lock(mutex);
        link = nullptr;
    }
};

// Where one video line's access units go; set from the link's thread, read
// on libdatachannel's.
struct RtcLiveLink::Outlet {
    std::mutex mutex;
    std::shared_ptr<LivePackets> packets;

    std::shared_ptr<LivePackets> get() {
        std::lock_guard lock(mutex);
        return packets;
    }
    void set(std::shared_ptr<LivePackets> p) {
        std::lock_guard lock(mutex);
        packets = std::move(p);
    }
};

namespace {

qint64 steadyMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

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

RtcLiveLink::RtcLiveLink(QObject* parent) : LiveLink(parent) {}

RtcLiveLink::~RtcLiveLink() {
    close();
}

void RtcLiveLink::open(BackendClient* client, const QStringList& mids) {
    close();
    m_client = client;
    m_guard = std::make_shared<Guard>();
    m_guard->link = this;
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

        for (const QString& mid : mids) {
            rtc::Description::Video video(mid.toStdString(), rtc::Description::Direction::RecvOnly);
            video.addH264Codec(96);
            video.addH265Codec(97);
            m_tracks[mid] = m_peer->addTrack(video);
            m_outlets[mid] = std::make_shared<Outlet>();
        }

        std::weak_ptr<Guard> guard = m_guard;
        // Opened by the client, in band, ordered and reliable, as the
        // backend wants; it must exist before the offer is made.
        m_ctl = m_peer->createDataChannel(LiveCtl::kLabel);
        m_ctl->onOpen([guard] {
            if (auto g = guard.lock())
                g->post([](RtcLiveLink* l) { emit l->ctlOpened(); });
        });
        m_ctl->onMessage([guard](rtc::message_variant data) {
            auto g = guard.lock();
            if (!g || !std::holds_alternative<std::string>(data))
                return;
            const QByteArray text = QByteArray::fromStdString(std::get<std::string>(data));
            g->post([text](RtcLiveLink* l) { emit l->ctlMessage(text); });
        });

        std::weak_ptr<rtc::PeerConnection> weakPeer = m_peer;
        m_peer->onStateChange([guard](rtc::PeerConnection::State state) {
            auto g = guard.lock();
            if (!g)
                return;
            if (state == rtc::PeerConnection::State::Connected)
                g->post([](RtcLiveLink* l) { emit l->connected(); });
            else if (state == rtc::PeerConnection::State::Failed ||
                     state == rtc::PeerConnection::State::Disconnected ||
                     state == rtc::PeerConnection::State::Closed)
                g->post([](RtcLiveLink* l) { l->fail(QStringLiteral("webrtc: the connection ended")); });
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
            g->post([sdp](RtcLiveLink* l) { l->sendOffer(sdp); });
        });
        m_peer->setLocalDescription(rtc::Description::Type::Offer);
    } catch (const std::exception& e) {
        fail(QStringLiteral("webrtc: %1").arg(QString::fromUtf8(e.what())));
    }
}

void RtcLiveLink::sendOffer(const QString& sdp) {
    if (!m_client || !m_peer)
        return;
    qCDebug(lcLiveView) << "live session offer with" << m_tracks.size() << "video lines," << sdp.toUtf8().size() << "bytes";
    // A reply to the offer of a link closed or deleted since is dropped, and
    // the session the server made for it is ended.
    std::weak_ptr<Guard> guard = m_guard;
    QPointer<BackendClient> client = m_client;
    QPointer<RtcLiveLink> self = this;
    m_client->sendRaw("POST", QString::fromLatin1(LiveSession::kPath), sdp.toUtf8(), "application/sdp",
                      m_client, [this, self, guard, client](QRestReply& reply) {
                          const auto g = guard.lock();
                          if (!self || !g || g != m_guard || !m_peer) {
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
                          const QByteArray location = reply.networkReply()->rawHeader("Location");
                          takeAnswer(QString::fromUtf8(reply.readBody()), QString::fromUtf8(location));
                      });
}

void RtcLiveLink::takeAnswer(const QString& sdp, const QString& location) {
    qCDebug(lcLiveView).noquote() << "live session" << location << "answer:\n" << sdp;
    m_location = location;
    const QMap<int, LivePackets::Codec> codecs = LiveSession::answerCodecs(sdp);
    if (codecs.isEmpty()) {
        fail(QStringLiteral("webrtc: the answer has no H.264 or H.265 video"));
        return;
    }
    try {
        for (const auto& [mid, track] : m_tracks) {
            // Receiver reports. The last handler of a chain sees incoming
            // packets first.
            auto chain = std::make_shared<CodecSwitch>(codecs);
            chain->addToChain(std::make_shared<rtc::RtcpReceivingSession>());
            track->setMediaHandler(chain);
            std::weak_ptr<Outlet> outlet = m_outlets[mid];
            track->onFrame(
                [outlet, codecs, mediaAt = m_mediaAt](rtc::binary data, rtc::FrameInfo info) {
                    mediaAt->store(steadyMs(), std::memory_order_relaxed);
                    const auto o = outlet.lock();
                    if (const auto packets = o ? o->get() : nullptr)
                        packets->push(QByteArray(reinterpret_cast<const char*>(data.data()),
                                                 qsizetype(data.size())),
                                      codecs.value(info.payloadType, LivePackets::Codec::None));
                });
        }
        m_peer->setRemoteDescription(rtc::Description(sdp.toStdString(), rtc::Description::Type::Answer));
    } catch (const std::exception& e) {
        fail(QStringLiteral("webrtc: %1").arg(QString::fromUtf8(e.what())));
    }
}

void RtcLiveLink::send(const QByteArray& message) {
    try {
        if (m_ctl && m_ctl->isOpen())
            m_ctl->send(message.toStdString());
    } catch (const std::exception& e) {
        qCDebug(lcLiveView) << "live session ctl send failed:" << e.what();
    }
}

qint64 RtcLiveLink::msSinceMedia() const {
    const qint64 at = m_mediaAt->load(std::memory_order_relaxed);
    return at < 0 ? -1 : steadyMs() - at;
}

void RtcLiveLink::setOutlet(const QString& mid, std::shared_ptr<LivePackets> packets) {
    if (const auto it = m_outlets.find(mid); it != m_outlets.end())
        it->second->set(std::move(packets));
}

void RtcLiveLink::fail(const QString& message, bool notOffered) {
    const bool wasOpen = m_guard != nullptr;
    close();
    if (wasOpen)
        emit failed(message, notOffered);
}

void RtcLiveLink::close() {
    if (m_guard) {
        m_guard->clear();
        m_guard.reset();
    }
    // The server keeps the session until told, or until it times out.
    if (!m_location.isEmpty() && m_client)
        m_client->sendRaw("DELETE", m_location, {}, {}, m_client, [](QRestReply&) {});
    m_location.clear();
    if (m_ctl) {
        m_ctl->resetCallbacks();
        m_ctl.reset();
    }
    if (m_peer) {
        auto peer = std::move(m_peer);
        peer->resetCallbacks();
        peer->close();
    }
    for (auto& [mid, outlet] : m_outlets)
        outlet->set(nullptr);
    m_tracks.clear();
    m_outlets.clear();
}
