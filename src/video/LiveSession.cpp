// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveSession.h"
#include "BackendClient.h"
#include "LiveCtl.h"
#include "LiveLink.h"
#include "LiveViewLogging.h"
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>

LiveSession::LiveSession(BackendClient* client, std::unique_ptr<LiveLink> link, int mids, QObject* parent)
    : QObject(parent), m_client(client), m_link(std::move(link)) {
    m_slots.resize(qBound(1, mids, kMaxMids));
    m_clock.start();
    // The backend ends a session whose client goes quiet.
    m_ping.setInterval(1000);
    connect(&m_ping, &QTimer::timeout, this, [this] {
        const qint64 ctl = m_heard.elapsed();
        const qint64 media = m_link->msSinceMedia();
        const qint64 quiet = media >= 0 ? std::min(ctl, media) : ctl;
        if (quiet > m_silenceTimeoutMs || ctl > m_ctlSilenceTimeoutMs) {
            linkFailed(QStringLiteral("webrtc: no reply from the backend for %1 ms").arg(ctl),
                       false);
            return;
        }
        send(LiveCtl::ping(++m_lastId));
    });
    m_idle.setSingleShot(true);
    connect(&m_idle, &QTimer::timeout, this, [this] {
        if (m_used == 0)
            close();
    });
    m_pace.setSingleShot(true);
    connect(&m_pace, &QTimer::timeout, this, &LiveSession::flushQueue);

    connect(m_link.get(), &LiveLink::connected, this, [this] {
        m_connected = true;
        for (const Slot& slot : std::as_const(m_slots))
            if (slot.lease)
                emit slot.lease->connected();
    });
    connect(m_link.get(), &LiveLink::ctlOpened, this, &LiveSession::ctlOpened);
    connect(m_link.get(), &LiveLink::ctlMessage, this, &LiveSession::ctlMessage);
    connect(m_link.get(), &LiveLink::failed, this, &LiveSession::linkFailed);

    // The offer goes on the next turn, so a failure to make it reaches the
    // tiles that lease mids meanwhile.
    QStringList names;
    for (int i = 0; i < m_slots.size(); ++i)
        names.append(midOf(i));
    QMetaObject::invokeMethod(
        this,
        [this, names] {
            if (m_ended)
                return;
            m_link->open(m_client, names);
            // Tiles that started meanwhile get their video lines now.
            for (int i = 0; i < m_slots.size(); ++i)
                if (m_slots[i].packets && !m_slots[i].gated && !m_ended)
                    m_link->setOutlet(midOf(i), m_slots[i].packets);
        },
        Qt::QueuedConnection);
}

LiveSession::~LiveSession() {
    close();
}

BackendClient* LiveSession::client() const {
    return m_client;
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

std::unique_ptr<LiveLease> LiveSession::lease() {
    if (m_ended)
        return nullptr;
    for (int i = 0; i < m_slots.size(); ++i) {
        if (m_slots[i].lease)
            continue;
        std::unique_ptr<LiveLease> lease(new LiveLease(this, i));
        m_slots[i].lease = lease.get();
        ++m_used;
        m_idle.stop();
        return lease;
    }
    return nullptr;
}

void LiveSession::start(LiveLease* lease, const Stream& stream, std::shared_ptr<LivePackets> packets) {
    Slot& slot = m_slots[lease->m_index];
    if (slot.packets && slot.packets != packets)
        slot.packets->close(QStringLiteral("webrtc: replaced"));
    slot.stream = stream;
    slot.packets = std::move(packets);
    slot.startId = 0;
    // The camera that played here before may still send a frame or two.
    slot.gated = slot.used;
    m_link->setOutlet(midOf(lease->m_index), slot.gated ? nullptr : slot.packets);
    if (m_open)
        sendStart(lease->m_index);
}

void LiveSession::sendStart(int index) {
    Slot& slot = m_slots[index];
    slot.startId = ++m_lastId;
    slot.used = true;
    // live.start replaces what the mid showed, so a stop still to go is dropped.
    m_pendingStops.remove(index);
    qCDebug(lcLiveView) << "live session start" << slot.stream.camera << slot.stream.quality << "on mid"
                        << midOf(index);
    send(LiveCtl::liveStart(slot.startId, slot.stream.camera, midOf(index), slot.stream.quality));
}

void LiveSession::setQuality(LiveLease* lease, const QString& quality) {
    Slot& slot = m_slots[lease->m_index];
    slot.stream.quality = quality;
    if (slot.startId)
        send(LiveCtl::qualitySet(++m_lastId, midOf(lease->m_index), quality));
}

void LiveSession::release(LiveLease* lease) {
    Slot& slot = m_slots[lease->m_index];
    if (slot.lease != lease)
        return;
    // Sent on the next turn, unless a tile starts a camera on the mid first.
    if (slot.startId && !m_ended)
        m_pendingStops.insert(lease->m_index);
    m_link->setOutlet(midOf(lease->m_index), nullptr);
    if (slot.packets)
        slot.packets->close(QStringLiteral("webrtc: stopped"));
    const bool used = slot.used;
    slot = Slot{};
    slot.used = used;
    --m_used;
    if (!m_flushPosted && !m_ended) {
        m_flushPosted = true;
        QMetaObject::invokeMethod(this, &LiveSession::flushStops, Qt::QueuedConnection);
    }
}

void LiveSession::flushStops() {
    m_flushPosted = false;
    if (m_ended)
        return;
    for (int index : std::as_const(m_pendingStops)) {
        qCDebug(lcLiveView) << "live session stop on mid" << midOf(index);
        send(LiveCtl::liveStop(++m_lastId, midOf(index)));
    }
    m_pendingStops.clear();
    if (m_used == 0)
        m_idle.start(m_connected || m_open ? m_idleTimeoutMs : 0);
}

void LiveSession::ctlOpened() {
    m_open = true;
    m_heard.start();
    m_ping.start();
    for (int i = 0; i < m_slots.size(); ++i)
        if (m_slots[i].lease && m_slots[i].packets && !m_slots[i].startId)
            sendStart(i);
}

void LiveSession::ctlMessage(const QByteArray& data) {
    m_heard.start();
    const LiveCtl::Reply reply = LiveCtl::read(data);
    if (reply.type == QLatin1String("quality.state")) {
        bool ok = false;
        const int index = reply.mid.toInt(&ok);
        if (!ok || index < 0 || index >= m_slots.size())
            return;
        Slot& slot = m_slots[index];
        // A camera stopped while the backend was still starting it plays anyway.
        if (!slot.lease || !slot.startId) {
            send(LiveCtl::liveStop(++m_lastId, reply.mid));
            return;
        }
        if (slot.gated && reply.id.toInt() == slot.startId) {
            slot.gated = false;
            m_link->setOutlet(reply.mid, slot.packets);
        }
        qCDebug(lcLiveView).noquote() << "live session plays" << reply.actual << "for" << slot.stream.quality
                                      << reply.reason << "on mid" << reply.mid << "for request"
                                      << reply.id.toString() << "of" << slot.startId;
        emit slot.lease->playing(reply.actual);
        return;
    }
    if (reply.type != QLatin1String("error") && reply.type != QLatin1String("unsupported"))
        return;
    qCDebug(lcLiveView) << "live session ctl" << reply.type << reply.code << reply.message;
    // Only a camera's start matters: a refused quality change keeps what plays.
    const int id = reply.id.toInt();
    for (const Slot& slot : std::as_const(m_slots)) {
        if (id && slot.lease && slot.startId == id) {
            emit slot.lease->failed(
                QStringLiteral("webrtc: %1").arg(reply.message.isEmpty() ? reply.code : reply.message), false,
                false);
            return;
        }
    }
}

void LiveSession::linkFailed(const QString& message, bool notOffered) {
    if (m_ended)
        return;
    const bool dropped = m_open;
    qCDebug(lcLiveView) << "live session failed:" << message << "with" << m_used << "tiles";
    QList<QPointer<LiveLease>> leases;
    for (const Slot& slot : std::as_const(m_slots))
        if (slot.lease)
            leases.append(slot.lease);
    // Ended first, so a tile that starts over gets a new session.
    end();
    for (const QPointer<LiveLease>& lease : std::as_const(leases))
        if (lease)
            emit lease->failed(message, notOffered, dropped);
}

void LiveSession::close() {
    end();
}

void LiveSession::end() {
    if (m_ended)
        return;
    m_ended = true;
    m_ping.stop();
    m_idle.stop();
    m_pace.stop();
    m_queue.clear();
    m_pendingStops.clear();
    m_link->close();
    for (Slot& slot : m_slots) {
        if (slot.lease)
            slot.lease->m_session = nullptr;
        if (slot.packets)
            slot.packets->close(QStringLiteral("webrtc: the session ended"));
        slot = Slot{};
    }
    m_used = 0;
    emit ended();
}

// The backend takes at most 32 ctl messages a second, pings included.
void LiveSession::send(const QByteArray& message) {
    m_queue.enqueue(message);
    flushQueue();
}

void LiveSession::flushQueue() {
    const qint64 now = m_clock.elapsed();
    while (!m_sent.isEmpty() && now - m_sent.head() >= 1000)
        m_sent.dequeue();
    while (!m_queue.isEmpty() && m_sent.size() < kMaxMessagesPerSecond) {
        m_link->send(m_queue.dequeue());
        m_sent.enqueue(now);
    }
    if (!m_queue.isEmpty() && !m_pace.isActive())
        m_pace.start(int(1000 - (now - m_sent.head())) + 1);
}

LiveLease::LiveLease(LiveSession* session, int index)
    : m_session(session), m_client(session->client()), m_index(index), m_mid(QString::number(index)) {}

LiveLease::~LiveLease() {
    if (m_session)
        m_session->release(this);
}

BackendClient* LiveLease::client() const {
    return m_client;
}

void LiveLease::start(const LiveSession::Stream& stream, std::shared_ptr<LivePackets> packets) {
    m_stream = stream;
    if (m_session)
        m_session->start(this, stream, std::move(packets));
    else if (packets)
        packets->close(QStringLiteral("webrtc: the session ended"));
}

void LiveLease::setQuality(const QString& quality) {
    if (quality == m_stream.quality)
        return;
    m_stream.quality = quality;
    if (m_session)
        m_session->setQuality(this, quality);
}
