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

// restreamUrl with the bound client's restream login as its user info, or
// restreamUrl unchanged when no login is known or it already has user info.
QUrl authenticated(const QString& restreamUrl);

} // namespace RestreamAuth
