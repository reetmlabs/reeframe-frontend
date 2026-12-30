// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QString>

#include <functional>

class QNetworkAccessManager;
class QSslCertificate;

// A site's server is trusted by the fingerprint of its certificate, pinned
// when the user accepts it, whoever signed the certificate.
namespace TlsPin {

// SHA-256 of the certificate's DER, as uppercase hex pairs joined by ':'.
QString fingerprint(const QSslCertificate& certificate);

// What a TLS connection found: the server's fingerprint, and whether it is
// the pinned one.
enum class Outcome { Match, Unpinned, Changed };
using Report = std::function<void(Outcome, const QString& fingerprint)>;

// While enforced(), every HTTPS reply of nam is held to pin(): certificate
// errors are ignored only for the pinned certificate, and a connection to
// any other server, or to one while nothing is pinned, is aborted before a
// request is sent. Otherwise Qt's usual certificate checks apply.
void guard(QNetworkAccessManager* nam, std::function<QString()> pin,
           std::function<bool()> enforced, Report report = {});

} // namespace TlsPin
