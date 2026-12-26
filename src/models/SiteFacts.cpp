// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "SiteFacts.h"

#include "AppDatabase.h"
#include "BackendClient.h"
#include "SiteManager.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QRestReply>
#include <QTimeZone>

namespace {
const char* const kBadgesKey = "site.badges";
constexpr int kPollMs = 60 * 1000;
}  // namespace

SiteFacts::SiteFacts(AppDatabase* db, SiteManager* sites, QObject* parent)
    : QObject(parent), m_db(db), m_sites(sites) {
    loadOverrides();
    const auto sitesChanged = [this] {
        rebuildBadges();
        refresh();
    };
    connect(sites, &QAbstractItemModel::modelReset, this, sitesChanged);
    connect(sites, &QAbstractItemModel::rowsInserted, this, sitesChanged);
    connect(sites, &QAbstractItemModel::rowsRemoved, this, sitesChanged);
    // A site's name or state changed: a site just signed in is asked at once.
    connect(sites, &QAbstractItemModel::dataChanged, this, [this] {
        rebuildBadges();
        for (int row = 0; row < m_sites->rowCount(); ++row) {
            const QString id = m_sites->index(row).data(SiteManager::SiteIdRole).toString();
            if (!m_free.contains(id))
                fetch(id);
        }
    });
    connect(sites, &SiteManager::activeSiteChanged, this, &SiteFacts::refresh);
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, &SiteFacts::refresh);
    m_poll.start();
    rebuildBadges();
    refresh();
}

QList<QColor> SiteFacts::palette() {
    return {QColor("#A78BFA"), QColor("#22C3E6"), QColor("#D8B98A"),
            QColor("#F472B6"), QColor("#94A3B8"), QColor("#E5E7EB")};
}

QString SiteFacts::codeFor(const QString& name, const QStringList& taken) {
    const QStringList words = name.split(QRegularExpression(QStringLiteral("[^\\w]+")),
                                         Qt::SkipEmptyParts);
    QStringList candidates;
    // A word that is already an acronym ("HQ Building") names the site.
    for (const QString& w : words)
        if (w.size() >= 2 && w.size() <= 3 && w == w.toUpper() && w.at(0).isLetter())
            candidates << w;
    if (words.size() >= 2) {
        candidates << (QString(words.at(0).at(0)) + words.at(1).at(0)).toUpper();
        if (words.size() >= 3)
            candidates << (QString(words.at(0).at(0)) + words.at(1).at(0) + words.at(2).at(0)).toUpper();
        candidates << (QString(words.at(0).at(0)) + words.at(1).left(2)).toUpper();
    }
    if (!words.isEmpty()) {
        candidates << words.at(0).left(2).toUpper();
        candidates << words.at(0).left(3).toUpper();
    }
    for (const QString& c : std::as_const(candidates))
        if (c.size() >= 2 && !taken.contains(c))
            return c;
    const QString base = candidates.isEmpty() ? QStringLiteral("S") : candidates.first().left(2);
    for (int i = 2; i < 100; ++i)
        if (!taken.contains(base + QString::number(i)))
            return base + QString::number(i);
    return base;
}

void SiteFacts::rebuildBadges() {
    if (!m_sites)
        return;
    QHash<QString, QString> codes;
    QHash<QString, QColor> colors;
    QVariantMap badges;
    QStringList taken(m_codeOverrides.cbegin(), m_codeOverrides.cend());
    const QList<QColor> hues = palette();
    for (int row = 0; row < m_sites->rowCount(); ++row) {
        const QModelIndex idx = m_sites->index(row);
        const QString id = idx.data(SiteManager::SiteIdRole).toString();
        QString code = m_codeOverrides.value(id);
        if (code.isEmpty()) {
            code = codeFor(idx.data(SiteManager::SiteNameRole).toString(), taken);
            taken << code;
        }
        codes.insert(id, code);
        colors.insert(id, m_colorOverrides.value(id, hues.at(row % hues.size())));
        badges.insert(id, QVariantMap{{QStringLiteral("code"), code},
                                      {QStringLiteral("color"), colors.value(id)},
                                      {QStringLiteral("name"), idx.data(SiteManager::SiteNameRole)}});
    }
    if (badges == m_badges)
        return;
    m_codes = codes;
    m_colors = colors;
    m_badges = badges;
    emit badgesChanged();
}

QString SiteFacts::shortCode(const QString& siteId) const { return m_codes.value(siteId); }

QColor SiteFacts::color(const QString& siteId) const {
    return m_colors.value(siteId, palette().constLast());
}

bool SiteFacts::codeTaken(const QString& code, const QString& exceptSite) const {
    for (auto it = m_codes.cbegin(); it != m_codes.cend(); ++it)
        if (it.key() != exceptSite && it.value().compare(code, Qt::CaseInsensitive) == 0)
            return true;
    return false;
}

QString SiteFacts::defaultShortCode(const QString& siteId) const {
    if (!m_sites)
        return {};
    QStringList taken;
    for (auto it = m_codes.cbegin(); it != m_codes.cend(); ++it)
        if (it.key() != siteId)
            taken << it.value();
    return codeFor(m_sites->siteName(siteId), taken);
}

QColor SiteFacts::defaultColor(const QString& siteId) const {
    const QList<QColor> hues = palette();
    const int row = m_sites ? m_sites->siteIndexById(siteId) : -1;
    return row < 0 ? hues.constLast() : hues.at(row % hues.size());
}

void SiteFacts::setShortCode(const QString& siteId, const QString& code) {
    const QString clean = code.trimmed().toUpper().left(3);
    if (clean.size() < 2)
        m_codeOverrides.remove(siteId);
    else
        m_codeOverrides.insert(siteId, clean);
    saveOverrides();
    rebuildBadges();
}

void SiteFacts::setColor(const QString& siteId, const QColor& color) {
    if (color.isValid())
        m_colorOverrides.insert(siteId, color);
    else
        m_colorOverrides.remove(siteId);
    saveOverrides();
    rebuildBadges();
}

void SiteFacts::loadOverrides() {
    const QJsonObject root =
        QJsonDocument::fromJson(m_db->preference(QLatin1String(kBadgesKey)).toUtf8()).object();
    for (auto it = root.begin(); it != root.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        if (!o["code"].toString().isEmpty())
            m_codeOverrides.insert(it.key(), o["code"].toString());
        if (QColor(o["color"].toString()).isValid())
            m_colorOverrides.insert(it.key(), QColor(o["color"].toString()));
    }
}

void SiteFacts::saveOverrides() const {
    QJsonObject root;
    QStringList ids = m_codeOverrides.keys() + m_colorOverrides.keys();
    ids.removeDuplicates();
    for (const QString& id : std::as_const(ids)) {
        QJsonObject o;
        if (m_codeOverrides.contains(id))
            o["code"] = m_codeOverrides.value(id);
        if (m_colorOverrides.contains(id))
            o["color"] = m_colorOverrides.value(id).name();
        root[id] = o;
    }
    m_db->setPreference(QLatin1String(kBadgesKey),
                        QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact)));
}

QString SiteFacts::otherTimeZone(const QString& siteId) const {
    const QString zone = timeZone(siteId);
    if (zone.isEmpty())
        return {};
    const QTimeZone tz(zone.toUtf8());
    const QDateTime now = QDateTime::currentDateTime();
    if (!tz.isValid() || tz.offsetFromUtc(now) == now.offsetFromUtc())
        return {};
    return zone;
}

QString SiteFacts::timestamp(const QString& timeZone) const {
    return formatNow(timeZone, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

QString SiteFacts::clock(const QString& timeZone) const {
    return formatNow(timeZone, QStringLiteral("HH:mm:ss"));
}

QString SiteFacts::formatNow(const QString& timeZone, const QString& format) {
    const QDateTime now = QDateTime::currentDateTime();
    const QTimeZone tz(timeZone.toUtf8());
    if (timeZone.isEmpty() || !tz.isValid() || tz.offsetFromUtc(now) == now.offsetFromUtc())
        return now.toString(format);
    return now.toTimeZone(tz).toString(format) + QLatin1Char(' ') + tz.abbreviation(now);
}

void SiteFacts::refresh() {
    if (!m_sites)
        return;
    for (int row = 0; row < m_sites->rowCount(); ++row)
        fetch(m_sites->index(row).data(SiteManager::SiteIdRole).toString());
}

void SiteFacts::fetch(const QString& siteId) {
    BackendClient* client = m_sites->clientForSite(siteId);
    if (!client || !client->hasSession())
        return;
    // Marked as asked, so a burst of state changes sends one request.
    if (!m_free.contains(siteId))
        m_free.insert(siteId, -1);
    client->get(QStringLiteral("/system/health"), this, [this, siteId](QRestReply& reply) {
        const auto doc = reply.isSuccess() ? reply.readJson() : std::nullopt;
        const QJsonObject health = doc && doc->isObject() ? doc->object() : QJsonObject();
        const QJsonObject storage = health.value("storage").toObject();
        const QString zone = health.value("timezone").toString();
        if (zone != m_systemZones.value(siteId)) {
            m_systemZones.insert(siteId, zone);
            emit factsChanged(siteId);
        }
        const qint64 free = storage.contains("available_bytes")
                                ? qint64(storage.value("available_bytes").toDouble())
                                : -1;
        const qint64 total =
            storage.contains("total_bytes") ? qint64(storage.value("total_bytes").toDouble()) : -1;
        if (m_free.value(siteId, -1) == free && m_total.value(siteId, -1) == total &&
            m_total.contains(siteId))
            return;
        m_free.insert(siteId, free);
        m_total.insert(siteId, total);
        emit factsChanged(siteId);
    });
    client->get(QStringLiteral("/system/settings"), this, [this, siteId](QRestReply& reply) {
        const auto doc = reply.isSuccess() ? reply.readJson() : std::nullopt;
        if (!doc || !doc->isArray())
            return;
        QString zone;
        for (const QJsonValue& v : doc->array())
            if (v["key"].toString() == QLatin1String("recordings.timezone"))
                zone = v["value"].toString();
        if (zone == m_zones.value(siteId))
            return;
        m_zones.insert(siteId, zone);
        emit factsChanged(siteId);
    });
}
