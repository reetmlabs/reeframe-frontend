// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LivePackets.h"
#include <chrono>

void LivePackets::push(QByteArray data, Codec codec) {
    const bool keyframe = isKeyframe(codec, data);
    {
        std::lock_guard lock(m_mutex);
        if (m_closed)
            return;
        if (m_queue.size() >= kMaxQueued) {
            m_queue.clear();
            m_waitingForKeyframe = true;
        }
        if (m_waitingForKeyframe && !keyframe)
            return;
        m_waitingForKeyframe = false;
        m_queue.push_back({std::move(data), codec, keyframe});
    }
    m_ready.notify_one();
}

bool LivePackets::pop(Packet* packet, int timeoutMs) {
    std::unique_lock lock(m_mutex);
    m_ready.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                     [this] { return !m_queue.empty() || m_closed; });
    if (m_queue.empty())
        return false;
    *packet = std::move(m_queue.front());
    m_queue.pop_front();
    return true;
}

void LivePackets::close(const QString& reason) {
    {
        std::lock_guard lock(m_mutex);
        if (m_closed)
            return;
        m_closed = true;
        m_reason = reason;
    }
    m_ready.notify_all();
}

bool LivePackets::isClosed(QString* reason) const {
    std::lock_guard lock(m_mutex);
    if (reason)
        *reason = m_reason;
    return m_closed;
}

bool LivePackets::isKeyframe(Codec codec, const QByteArray& data) {
    const auto* p = reinterpret_cast<const unsigned char*>(data.constData());
    const qsizetype n = data.size();
    for (qsizetype i = 0; i + 3 < n; ++i) {
        if (p[i] != 0 || p[i + 1] != 0 || p[i + 2] != 1)
            continue;
        const unsigned char header = p[i + 3];
        if (codec == Codec::H264 && (header & 0x1f) == 5)
            return true;
        // H.265 IRAP pictures: BLA, IDR and CRA, types 16 to 23.
        if (codec == Codec::H265) {
            const int type = (header >> 1) & 0x3f;
            if (type >= 16 && type <= 23)
                return true;
        }
        i += 2;
    }
    return false;
}
