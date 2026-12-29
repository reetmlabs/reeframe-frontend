// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "PinnedTlsTunnel.h"
#include "TlsPin.h"

#include <QMutex>
#include <QPointer>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>

class TunnelWorker : public QObject {
  public:
    TunnelWorker(const QString& host, quint16 port, const QString& fingerprint,
                 std::shared_ptr<std::atomic<bool>> refused)
        : m_host(host), m_port(port), m_fingerprint(fingerprint), m_refused(std::move(refused)) {}

    quint16 listen() {
        m_server = new QTcpServer(this);
        m_server->setMaxPendingConnections(1);
        QObject::connect(m_server, &QTcpServer::newConnection, this, [this] { accept(); });
        return m_server->listen(QHostAddress::LocalHost, 0) ? m_server->serverPort() : 0;
    }

    void shutDown() {
        delete m_local;
        delete m_remote;
        delete m_server;
    }

    QString seen() const {
        QMutexLocker lock(&m_seenMutex);
        return m_seen;
    }

  private:
    void accept() {
        QTcpSocket* local = m_server->nextPendingConnection();
        // One connection only: the decoder's.
        m_server->close();
        if (!local)
            return;
        m_local = local;
        m_remote = new QSslSocket(this);
        // The pin decides, not the certificate's signer: verify by hand once
        // the handshake is done, before anything is sent.
        m_remote->setPeerVerifyMode(QSslSocket::QueryPeer);
        QObject::connect(m_remote, &QSslSocket::encrypted, this, [this] {
            const QString seen = TlsPin::fingerprint(m_remote->peerCertificate());
            {
                QMutexLocker lock(&m_seenMutex);
                m_seen = seen;
            }
            if (seen.compare(m_fingerprint, Qt::CaseInsensitive) != 0) {
                m_refused->store(true);
                closeBoth();
                return;
            }
            m_trusted = true;
            if (!m_pending.isEmpty())
                m_remote->write(std::exchange(m_pending, {}));
        });
        QObject::connect(m_local, &QTcpSocket::readyRead, this, [this] {
            const QByteArray data = m_local->readAll();
            if (m_trusted)
                m_remote->write(data);
            else
                m_pending += data;
        });
        QObject::connect(m_remote, &QSslSocket::readyRead, this, [this] {
            if (m_trusted)
                m_local->write(m_remote->readAll());
        });
        QObject::connect(m_local, &QTcpSocket::disconnected, this, [this] { closeBoth(); });
        QObject::connect(m_remote, &QSslSocket::disconnected, this, [this] { closeBoth(); });
        QObject::connect(m_remote, &QSslSocket::errorOccurred, this, [this] { closeBoth(); });
        m_remote->connectToHostEncrypted(m_host, m_port);
    }

    void closeBoth() {
        if (m_remote)
            m_remote->abort();
        if (m_local) {
            if (m_trusted && m_remote && m_remote->bytesAvailable())
                m_local->write(m_remote->readAll());
            m_local->disconnectFromHost();
        }
    }

    QString m_host;
    quint16 m_port;
    QString m_fingerprint;
    std::shared_ptr<std::atomic<bool>> m_refused;
    QTcpServer* m_server = nullptr;
    QPointer<QTcpSocket> m_local;
    QPointer<QSslSocket> m_remote;
    bool m_trusted = false;
    QByteArray m_pending;
    mutable QMutex m_seenMutex;
    QString m_seen;
};

PinnedTlsTunnel::PinnedTlsTunnel(const QString& host, quint16 port, const QString& fingerprint)
    : m_thread(std::make_unique<QThread>()) {
    m_worker = new TunnelWorker(host, port, fingerprint, m_refused);
    m_worker->moveToThread(m_thread.get());
    m_thread->start();
    QMetaObject::invokeMethod(
        m_worker, [this] { m_localPort = m_worker->listen(); }, Qt::BlockingQueuedConnection);
}

PinnedTlsTunnel::~PinnedTlsTunnel() {
    QMetaObject::invokeMethod(
        m_worker, [this] { m_worker->shutDown(); }, Qt::BlockingQueuedConnection);
    m_thread->quit();
    m_thread->wait();
    delete m_worker;
}

QString PinnedTlsTunnel::seenFingerprint() const { return m_worker->seen(); }
