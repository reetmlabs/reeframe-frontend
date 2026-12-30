// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QCoreApplication>
#include <QStringList>

// The event type groups people filter by, and the server's event types in
// each.
namespace EventTypes {

struct Group {
    const char* id;
    const char* title; // translated in the "EventTypes" context
    const char* icon;
    QStringList types;
};

inline const QList<Group>& groups() {
    static const QList<Group> list{
        {"motion", QT_TRANSLATE_NOOP("EventTypes", "Motion"), "walk",
         {"motion_started", "motion_detected", "motion"}},
        {"tamper", QT_TRANSLATE_NOOP("EventTypes", "Tamper"), "eye-off",
         {"tamper_detected", "scene_change"}},
        {"pipeline", QT_TRANSLATE_NOOP("EventTypes", "Pipeline"), "route", {"pipeline_run_failed"}},
        {"system", QT_TRANSLATE_NOOP("EventTypes", "System"), "alert-triangle",
         {"camera_offline", "camera_online", "disk_low", "disk_recovered", "license_expiring"}},
    };
    return list;
}

inline QString title(const Group& g) {
    return QCoreApplication::translate("EventTypes", g.title);
}

inline QStringList allIds() {
    QStringList ids;
    for (const Group& g : groups())
        ids << QLatin1String(g.id);
    return ids;
}

// The server's types of the given groups.
inline QStringList serverTypes(const QStringList& ids) {
    QStringList out;
    for (const Group& g : groups())
        if (ids.contains(QLatin1String(g.id)))
            out << g.types;
    return out;
}

// The group of a server event type, or "".
inline QString groupOf(const QString& type) {
    for (const Group& g : groups())
        if (g.types.contains(type))
            return QLatin1String(g.id);
    return {};
}

} // namespace EventTypes
