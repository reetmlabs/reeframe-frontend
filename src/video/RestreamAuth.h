// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QString>
#include <QUrl>

class BackendClient;

// Restream URLs from the API carry no credentials. This maps each restream
// server (scheme, host and port) to the backend client that knows its login,
// so a player can add the login only to the URL it hands to the decoder.
namespace RestreamAuth {

// Records that restreamUrl's server belongs to client. Empty URLs are ignored.
void bind(const QString& restreamUrl, BackendClient* client);

// The restream login for restreamUrl's server, or none. It goes to the
// decoder next to the URL, never into it.
struct Login {
    QString username;
    QString password;
    bool isEmpty() const { return username.isEmpty(); }
};
Login loginFor(const QString& restreamUrl);

} // namespace RestreamAuth
