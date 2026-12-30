// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "TlsPin.h"

#include <QCryptographicHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSslCertificate>
#include <QSslConfiguration>

QString TlsPin::fingerprint(const QSslCertificate& certificate) {
    if (certificate.isNull())
        return {};
    return QString::fromLatin1(certificate.digest(QCryptographicHash::Sha256).toHex(':').toUpper());
}

void TlsPin::guard(QNetworkAccessManager* nam, std::function<QString()> pin,
                   std::function<bool()> enforced, Report report) {
    auto outcomeFor = [pin](const QString& seen) {
        const QString pinned = pin();
        if (pinned.isEmpty())
            return Outcome::Unpinned;
        return pinned.compare(seen, Qt::CaseInsensitive) == 0 ? Outcome::Match : Outcome::Changed;
    };
    QObject::connect(nam, &QNetworkAccessManager::sslErrors, nam,
                     [outcomeFor, enforced, report](QNetworkReply* reply,
                                                    const QList<QSslError>& errors) {
                         if (!enforced())
                             return;
                         const QString seen =
                             fingerprint(reply->sslConfiguration().peerCertificate());
                         const Outcome outcome = outcomeFor(seen);
                         // A self-signed certificate is fine once it is the pinned one.
                         if (outcome == Outcome::Match)
                             reply->ignoreSslErrors(errors);
                         else if (report)
                             report(outcome, seen);
                     });
    // Called once the handshake is done and before any request data goes
    // out, also for certificates nothing complained about.
    QObject::connect(nam, &QNetworkAccessManager::encrypted, nam,
                     [outcomeFor, enforced, report](QNetworkReply* reply) {
                         if (!enforced())
                             return;
                         const QString seen =
                             fingerprint(reply->sslConfiguration().peerCertificate());
                         const Outcome outcome = outcomeFor(seen);
                         if (outcome != Outcome::Match)
                             reply->abort();
                         if (report)
                             report(outcome, seen);
                     });
}
