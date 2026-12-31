// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QByteArray>
#include <QString>
#include <condition_variable>
#include <deque>
#include <mutex>

// Video access units handed from a WebRTC session to the decoder's worker.
// Thread safe: the session pushes from its network thread, the decoder pops
// on its own. When the decoder falls behind, the queue is emptied and waits
// for the next keyframe, so it never grows and decoding never starts from a
// frame whose references are gone.
class LivePackets {
  public:
    enum class Codec { None, H264, H265 };
    struct Packet {
        // Annex B: NAL units after 00 00 01 or 00 00 00 01.
        QByteArray data;
        Codec codec = Codec::None;
        bool keyframe = false;
    };

    static constexpr std::size_t kMaxQueued = 120;

    // Adds an access unit, marking keyframes itself.
    void push(QByteArray data, Codec codec);
    // Waits up to timeoutMs for an access unit. False when none came or the
    // queue is closed and empty.
    bool pop(Packet* packet, int timeoutMs);
    // No more packets will come; reason says why, for the decoder to report.
    void close(const QString& reason);
    bool isClosed(QString* reason = nullptr) const;

    // Whether an Annex B access unit holds an IDR picture (H.264) or an
    // IRAP picture (H.265), from which decoding can start.
    static bool isKeyframe(Codec codec, const QByteArray& data);

  private:
    mutable std::mutex m_mutex;
    std::condition_variable m_ready;
    std::deque<Packet> m_queue;
    bool m_waitingForKeyframe = true;
    bool m_closed = false;
    QString m_reason;
};
