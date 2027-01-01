// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QByteArray>
#include <QString>
#include <QVariant>

// Messages on a live session's "ctl" DataChannel: one JSON object each, with
// id, type and v (always 1). The backend's side is described in
// reeframe-backend-reeflow crates/vms-api/src/routes/live_sessions.md.
namespace LiveCtl {

inline constexpr char kLabel[] = "ctl";

// Requests the app sends.
QByteArray liveStart(int id, const QString& camera, const QString& mid, const QString& quality);
QByteArray liveStop(int id, const QString& mid);
QByteArray qualitySet(int id, const QString& mid, const QString& quality);
QByteArray ping(int id);

// A message from the backend, with the fields the app uses.
struct Reply {
    // Empty for anything unreadable, or of another version.
    QString type;
    // The request's id, or null for a notice the server sent on its own.
    QVariant id;
    // quality.state
    QString mid;
    QString actual;
    QString reason;
    // error
    QString code;
    QString message;
};
Reply read(const QByteArray& data);

} // namespace LiveCtl
