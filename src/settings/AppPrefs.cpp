// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppPrefs.h"
#include "AppDatabase.h"
#include "EventTypes.h"
#include "ThemeManager.h"

AppPrefs::AppPrefs(AppDatabase* db, ThemeManager* theme, QObject* parent)
    : QObject(parent), m_db(db), m_themeManager(theme),
      m_notifyTypes(EventTypes::allIds()) {
    if (m_db) {
        auto pref = [this](const char* key, const QString& fallback) {
            return m_db->preference(QStringLiteral("app.") + QLatin1String(key), fallback);
        };
        const QString t = pref("theme", m_theme);
        if (theme && theme->presets().contains(t))
            m_theme = t;
        m_interfaceSize = qBound(0, pref("interface_size", QStringLiteral("1")).toInt(), 2);
        m_nameStrip = pref("name_strip", QStringLiteral("1")) == QLatin1String("1");
        m_jumpSeconds = qMax(1, pref("jump_seconds", QStringLiteral("10")).toInt());
        m_notifyDesktop = pref("notify_desktop", QStringLiteral("1")) == QLatin1String("1");
        m_notifySound = pref("notify_sound", QStringLiteral("0")) == QLatin1String("1");
        const QString types = pref("notify_types", m_notifyTypes.join(QLatin1Char(',')));
        m_notifyTypes = types.split(QLatin1Char(','), Qt::SkipEmptyParts);
    }
    if (m_themeManager) {
        m_themeManager->applyPreset(m_theme);
        m_themeManager->setInterfaceSize(m_interfaceSize);
    }
}

void AppPrefs::save(const QString& key, const QString& value) {
    if (m_db)
        m_db->setPreference(QStringLiteral("app.") + key, value);
    emit changed();
}

void AppPrefs::setTheme(const QString& theme) {
    if (theme == m_theme || (m_themeManager && !m_themeManager->presets().contains(theme)))
        return;
    m_theme = theme;
    if (m_themeManager)
        m_themeManager->applyPreset(theme);
    save(QStringLiteral("theme"), theme);
}

void AppPrefs::setInterfaceSize(int size) {
    size = qBound(0, size, 2);
    if (size == m_interfaceSize)
        return;
    m_interfaceSize = size;
    if (m_themeManager)
        m_themeManager->setInterfaceSize(size);
    save(QStringLiteral("interface_size"), QString::number(size));
}

void AppPrefs::setNameStrip(bool on) {
    if (on == m_nameStrip)
        return;
    m_nameStrip = on;
    save(QStringLiteral("name_strip"), on ? QStringLiteral("1") : QStringLiteral("0"));
}

void AppPrefs::setJumpSeconds(int seconds) {
    if (seconds < 1 || seconds == m_jumpSeconds)
        return;
    m_jumpSeconds = seconds;
    save(QStringLiteral("jump_seconds"), QString::number(seconds));
}

void AppPrefs::setNotifyDesktop(bool on) {
    if (on == m_notifyDesktop)
        return;
    m_notifyDesktop = on;
    save(QStringLiteral("notify_desktop"), on ? QStringLiteral("1") : QStringLiteral("0"));
}

void AppPrefs::setNotifySound(bool on) {
    if (on == m_notifySound)
        return;
    m_notifySound = on;
    save(QStringLiteral("notify_sound"), on ? QStringLiteral("1") : QStringLiteral("0"));
}

void AppPrefs::setNotifyTypes(const QStringList& types) {
    if (types == m_notifyTypes)
        return;
    m_notifyTypes = types;
    save(QStringLiteral("notify_types"), types.join(QLatin1Char(',')));
}

void AppPrefs::setNotifyType(const QString& group, bool on) {
    QStringList types = m_notifyTypes;
    types.removeAll(group);
    if (on)
        types << group;
    setNotifyTypes(types);
}
