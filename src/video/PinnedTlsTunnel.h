// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QString>

#include <atomic>
#include <memory>

class QThread;
class TunnelWorker;

// Plays an rtsps:// restream through a certificate pin. FFmpeg's own TLS
// can't be told which certificate to accept, so the decoder talks plain
// RTSP to this tunnel on 127.0.0.1 instead, and the tunnel opens the TLS
// connection to the server. It sends nothing on, either way, until the
// server has shown the certificate with the pinned fingerprint.
//
// It takes one local connection, the decoder's. The restream login travels
// inside it, in FFmpeg's own RTSP requests, so nothing else on this computer
// can play the stream through the tunnel.
//
// The tunnel runs on a thread of its own and can be made and destroyed from
// any thread, such as the decoder's worker.
class PinnedTlsTunnel {
  public:
    PinnedTlsTunnel(const QString& host, quint16 port, const QString& fingerprint);
    ~PinnedTlsTunnel();
    PinnedTlsTunnel(const PinnedTlsTunnel&) = delete;
    PinnedTlsTunnel& operator=(const PinnedTlsTunnel&) = delete;

    // The local port to connect to, or 0 when it couldn't listen.
    quint16 localPort() const { return m_localPort; }
    // True once the server showed another certificate than the pinned one.
    bool refused() const { return m_refused->load(); }
    // The fingerprint the server showed, once it did.
    QString seenFingerprint() const;

  private:
    std::unique_ptr<QThread> m_thread;
    TunnelWorker* m_worker = nullptr;
    quint16 m_localPort = 0;
    std::shared_ptr<std::atomic<bool>> m_refused = std::make_shared<std::atomic<bool>>(false);
};
