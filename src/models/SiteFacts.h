// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QColor>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class AppDatabase;
class SiteManager;

// What the app knows about each site beyond its connection: the badge that
// tells sites apart on tiles (a short code and a colour), the free space of
// its recording storage and its time zone (both from GET /system/health; a
// site that doesn't report its zone there falls back to the
// recordings.timezone setting at GET /system/settings), each asked through
// the site's own client.
class SiteFacts : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SiteFacts)
    QML_SINGLETON

    // Every site's badge for bindings: {siteId: {code, color, name}}.
    Q_PROPERTY(QVariantMap badges READ badges NOTIFY badgesChanged)

  public:
    static SiteFacts* create(QQmlEngine*, QJSEngine*) { return QmlInstance<SiteFacts>::get(); }

    SiteFacts(AppDatabase* db, SiteManager* sites, QObject* parent = nullptr);

    // 2 or 3 letters from the site name ("HQ", "DE"), unique in the app.
    Q_INVOKABLE QString shortCode(const QString& siteId) const;
    // One of six hues that avoid the status colours, given in site order.
    Q_INVOKABLE QColor color(const QString& siteId) const;
    QVariantMap badges() const { return m_badges; }
    // Overrides, kept in this app's settings. An empty code or an invalid
    // colour goes back to the default.
    Q_INVOKABLE void setShortCode(const QString& siteId, const QString& code);
    Q_INVOKABLE void setColor(const QString& siteId, const QColor& color);
    // Whether a site other than exceptSite has this code.
    bool codeTaken(const QString& code, const QString& exceptSite) const;
    // What the site gets without an override.
    QString defaultShortCode(const QString& siteId) const;
    QColor defaultColor(const QString& siteId) const;

    // -1 while unknown (not signed in, no health.read, no storage reported).
    qint64 freeBytes(const QString& siteId) const { return m_free.value(siteId, -1); }
    qint64 totalBytes(const QString& siteId) const { return m_total.value(siteId, -1); }
    // IANA name, "" while unknown: the site's own (`timezone` at
    // /system/health), else its recordings.timezone setting.
    QString timeZone(const QString& siteId) const {
        const QString own = m_systemZones.value(siteId);
        return own.isEmpty() ? m_zones.value(siteId) : own;
    }
    // The site's zone when it differs from this computer's right now, else "".
    QString otherTimeZone(const QString& siteId) const;
    // "2026-12-25 08:32:10", in timeZone with its abbreviation after the time
    // ("… EST") when that zone differs from this computer's.
    Q_INVOKABLE QString timestamp(const QString& timeZone) const;
    // The time alone ("08:32:10"), in timeZone like timestamp().
    Q_INVOKABLE QString clock(const QString& timeZone) const;

    // Asks every signed-in site again.
    Q_INVOKABLE void refresh();

    // Pure helpers, public for the unit tests.
    static QString codeFor(const QString& name, const QStringList& taken);
    static QList<QColor> palette();
    // Now in format, in timeZone with its abbreviation when it differs from
    // this computer's.
    static QString formatNow(const QString& timeZone, const QString& format);

  signals:
    // Free space or time zone of a site changed.
    void factsChanged(const QString& siteId);
    void badgesChanged();

  private:
    void rebuildBadges();
    void fetch(const QString& siteId);
    void loadOverrides();
    void saveOverrides() const;

    AppDatabase* m_db;
    QPointer<SiteManager> m_sites;
    QHash<QString, QString> m_codes;
    QHash<QString, QColor> m_colors;
    QVariantMap m_badges;
    QHash<QString, QString> m_codeOverrides;
    QHash<QString, QColor> m_colorOverrides;
    QHash<QString, qint64> m_free;
    QHash<QString, qint64> m_total;
    QHash<QString, QString> m_zones;
    QHash<QString, QString> m_systemZones;
    QTimer m_poll;
};
