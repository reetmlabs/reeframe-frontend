// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QString>
#include <QUrl>

class BackendClient;

// Restream URLs from the API carry no credentials. This maps each restream
// server (scheme, host and port) to the backend client that knows its login,
// and the certificate an rtsps server must show, for the player to hand to
// the decoder next to the URL.
namespace RestreamAuth {

// Records that restreamUrl's server belongs to client, and for rtsps the
// certificate fingerprint the API gave with it. Empty URLs are ignored.
void bind(const QString& restreamUrl, BackendClient* client, const QString& fingerprint = {});

// The restream login for restreamUrl's server, or none, and for rtsps the
// fingerprint its certificate must have. They go to the decoder next to the
// URL, never into it.
struct Login {
    QString username;
    QString password;
    QString fingerprint;
    bool isEmpty() const { return username.isEmpty(); }
};
Login loginFor(const QString& restreamUrl);

// The site client restreamUrl's server belongs to, or null; for WebRTC,
// which reaches the same stream through that site.
BackendClient* clientFor(const QString& restreamUrl);

// The fingerprint an rtsps restream is held to: the site's pinned one, which
// the user checked, else the one the API gave.
QString fingerprintFor(const QString& pinned, const QString& announced);

} // namespace RestreamAuth
