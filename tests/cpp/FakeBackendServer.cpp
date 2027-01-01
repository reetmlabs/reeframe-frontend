// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "FakeBackendServer.h"

#include <QDateTime>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCryptographicHash>
#include <QSslCertificate>
#include <QSslKey>
#include <QSslSocket>
#include <QTcpSocket>

#include "TestTls.h"

namespace {

QByteArray httpResponse(int status, const QByteArray& body,
                        const QByteArray& contentType = "application/json",
                        const QByteArray& location = {}) {
    static const QHash<int, QByteArray> reasons{
        {200, "OK"},          {201, "Created"},  {204, "No Content"},
        {401, "Unauthorized"}, {404, "Not Found"}, {405, "Method Not Allowed"},
        {409, "Conflict"}};
    QByteArray head = "HTTP/1.1 " + QByteArray::number(status) + " " +
                      reasons.value(status, "Error") + "\r\n";
    if (!contentType.isEmpty())
        head += "Content-Type: " + contentType + "\r\n";
    if (!location.isEmpty())
        head += "Location: " + location + "\r\n";
    return head + "Content-Length: " + QByteArray::number(body.size()) +
           "\r\n"
           "Connection: close\r\n"
           "\r\n" +
           body;
}

QString fingerprintOf(const char* pem) {
    const QSslCertificate certificate(QByteArray(pem), QSsl::Pem);
    return QString::fromLatin1(certificate.digest(QCryptographicHash::Sha256).toHex(':').toUpper());
}

} // namespace

void FakeTlsServer::incomingConnection(qintptr handle) {
    if (!tls) {
        QTcpServer::incomingConnection(handle);
        return;
    }
    auto* socket = new QSslSocket(this);
    if (!socket->setSocketDescriptor(handle)) {
        delete socket;
        return;
    }
    const bool other = tls == 2;
    socket->setLocalCertificate(QSslCertificate(
        QByteArray(other ? TestTls::kOtherCertificate : TestTls::kCertificate), QSsl::Pem));
    socket->setPrivateKey(
        QSslKey(QByteArray(other ? TestTls::kOtherKey : TestTls::kKey), QSsl::Ec, QSsl::Pem));
    socket->setPeerVerifyMode(QSslSocket::VerifyNone);
    // A client that refuses the certificate just goes away.
    connect(socket, &QSslSocket::sslErrors, socket, [] {});
    socket->startServerEncryption();
    addPendingConnection(socket);
}

void FakeBackendServer::setTls(int tls) {
    if (m_server.tls == tls)
        return;
    m_server.tls = tls;
    // Connections accepted under the old setting would still finish their
    // handshake with the old certificate, so they are dropped.
    for (QTcpSocket* socket : m_server.findChildren<QTcpSocket*>(Qt::FindDirectChildrenOnly))
        socket->abort();
    if (m_store) {
        m_store->setBaseUrl(url());
        m_store->setRestreamFingerprint(tls == 1 ? fingerprint() : tls == 2 ? otherFingerprint() : QString());
    }
    emit urlChanged();
}

QString FakeBackendServer::fingerprint() { return fingerprintOf(TestTls::kCertificate); }
QString FakeBackendServer::otherFingerprint() { return fingerprintOf(TestTls::kOtherCertificate); }

FakeBackendServer::FakeBackendServer(bool acceptsTokens, QObject* parent)
    : QObject(parent), m_acceptsTokens(acceptsTokens) {
    connect(&m_server, &QTcpServer::newConnection, this, &FakeBackendServer::onNewConnection);
    m_server.listen(QHostAddress::LocalHost, 0);
}

FakeBackendServer::FakeBackendServer(const QString& scenarioPath, quint16 port, QObject* parent)
    : QObject(parent), m_acceptsTokens(true), m_store(std::make_unique<FakeBackendStore>()) {
    connect(&m_server, &QTcpServer::newConnection, this, &FakeBackendServer::onNewConnection);
    QString error;
    if (!m_store->load(scenarioPath, &error))
        qFatal("FakeBackendServer: can't load scenario %s: %s", qPrintable(scenarioPath),
               qPrintable(error));
    if (!m_server.listen(QHostAddress::LocalHost, port))
        qFatal("FakeBackendServer: can't listen on port %d", port);
    m_store->setBaseUrl(url());
}

FakeBackendServer::~FakeBackendServer() = default;

QString FakeBackendServer::url() const {
    return QStringLiteral("%1://127.0.0.1:%2")
        .arg(m_server.tls ? QStringLiteral("https") : QStringLiteral("http"))
        .arg(m_server.serverPort());
}

void FakeBackendServer::onNewConnection() {
    while (QTcpSocket* socket = m_server.nextPendingConnection()) {
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
            const QByteArray request = socket->peek(socket->bytesAvailable());
            const qsizetype headersEnd = request.indexOf("\r\n\r\n");
            if (headersEnd < 0)
                return;
            // Wait for the body too, so a POST isn't answered before it has
            // been fully sent.
            const QByteArray lengthHeader = "content-length:";
            qsizetype bodyLength = 0;
            for (const QByteArray& line : request.left(headersEnd).split('\n')) {
                if (line.trimmed().toLower().startsWith(lengthHeader))
                    bodyLength = line.trimmed().mid(lengthHeader.size()).trimmed().toLongLong();
            }
            if (request.size() < headersEnd + 4 + bodyLength)
                return;
            socket->readAll();
            // Request line: "GET /cameras HTTP/1.1"
            const QList<QByteArray> requestLine = request.left(request.indexOf("\r\n")).split(' ');
            const QByteArray path = requestLine.value(1);
            if (m_store) {
                ++m_requestCountByPath[QString::fromUtf8(path)];
                emit requestReceived(QString::fromUtf8(requestLine.value(0)), QString::fromUtf8(path));
                QByteArray authorization;
                for (const QByteArray& line : request.left(headersEnd).split('\n')) {
                    if (line.trimmed().toLower().startsWith("authorization:"))
                        authorization = line.trimmed().mid(14).trimmed();
                }
                const auto response =
                    m_store->handle(requestLine.value(0), path,
                                    request.mid(headersEnd + 4, bodyLength), authorization);
                socket->write(httpResponse(response.status, response.body, response.contentType,
                                          response.location));
            } else {
                socket->write(respond(path));
            }
            socket->disconnectFromHost();
        });
    }
}

QByteArray FakeBackendServer::respond(const QByteArray& path) {
    ++m_requestCountByPath[QString::fromUtf8(path)];
    if (path == "/health") {
        QJsonObject body;
        if (!m_version.isEmpty())
            body["version"] = m_version;
        return httpResponse(200, QJsonDocument(body).toJson(QJsonDocument::Compact));
    }
    ++m_requestCount;
    emit requestCountChanged();
    if (m_routeResponses.contains(QString::fromUtf8(path)))
        return httpResponse(200, m_routeResponses.value(QString::fromUtf8(path)));
    for (auto it = m_routeResponses.cbegin(); it != m_routeResponses.cend(); ++it) {
        if (it.key().endsWith('*') && QString::fromUtf8(path).startsWith(it.key().chopped(1)))
            return httpResponse(200, it.value());
    }
    if (path == "/restream/credentials" && m_acceptsTokens) {
        if (m_restreamPassword.isEmpty())
            return httpResponse(404, R"({"error":"not found"})");
        const QJsonObject body{{"username", "restream"}, {"password", m_restreamPassword}};
        return httpResponse(200, QJsonDocument(body).toJson(QJsonDocument::Compact));
    }
    if (path != "/auth/refresh") {
        return m_acceptsTokens ? httpResponse(200, "[]")
                               : httpResponse(401, R"({"error":"unauthorized"})");
    }

    // A distinct, decodable JWT each time, so the client sees a genuinely new
    // token with an expiry far enough out that its renewal timer stays quiet.
    const QJsonObject claims{{"exp", QDateTime::currentSecsSinceEpoch() + 3600},
                             {"n", ++m_issuedTokens}};
    const QByteArray payload = QJsonDocument(claims).toJson(QJsonDocument::Compact).toBase64(
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    const QJsonObject body{{"access_token", QString::fromLatin1("e30." + payload + ".sig")}};
    return httpResponse(200, QJsonDocument(body).toJson(QJsonDocument::Compact));
}
