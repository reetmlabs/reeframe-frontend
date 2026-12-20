// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ShellViewModel.h"

#include "AppDatabase.h"
#include "CommandRegistry.h"

#include <QCoreApplication>

namespace {

struct Area {
    const char* id;
    const char* title;
    const char* icon;
    const char* group;
};

// In icon column order. "watch" areas come first, then a divider, then "setup".
constexpr Area kAreas[] = {
    {"live", QT_TRANSLATE_NOOP("Shell", "Live"), "layout-grid", "watch"},
    {"search", QT_TRANSLATE_NOOP("Shell", "Search"), "history", "watch"},
    {"events", QT_TRANSLATE_NOOP("Shell", "Events"), "bell", "watch"},
    {"cameras", QT_TRANSLATE_NOOP("Shell", "Cameras"), "video", "setup"},
    {"automation", QT_TRANSLATE_NOOP("Shell", "Automation"), "route", "setup"},
    {"sites", QT_TRANSLATE_NOOP("Shell", "Sites"), "world", "setup"},
    {"users", QT_TRANSLATE_NOOP("Shell", "Users and roles"), "users", "setup"},
    {"audit", QT_TRANSLATE_NOOP("Shell", "Activity log"), "shield-check", "setup"},
    {"health", QT_TRANSLATE_NOOP("Shell", "System health"), "activity", "setup"},
};

const QString kAreaKey = QStringLiteral("shell/area");
const QString kSidePanelKey = QStringLiteral("shell/sidePanel");
const QString kInspectorKey = QStringLiteral("shell/inspector");
const QString kTimelineKey = QStringLiteral("shell/timeline");

bool readBool(AppDatabase* db, const QString& key, bool fallback) {
    const QString v = db ? db->preference(key) : QString();
    return v.isEmpty() ? fallback : v == QLatin1String("1");
}

} // namespace

ShellViewModel::ShellViewModel(AppDatabase* db, CommandRegistry* commands, QObject* parent)
    : QObject(parent), m_db(db), m_commands(commands) {
    if (m_db) {
        const QString area = m_db->preference(kAreaKey);
        if (isArea(area))
            m_area = area;
    }
    for (const Area& a : kAreas) {
        const QString stored =
            m_db ? m_db->preference(QStringLiteral("shell/section/") + QLatin1String(a.id)) : QString();
        if (!stored.isEmpty())
            m_sections.insert(QLatin1String(a.id), stored);
    }
    m_sidePanel = readBool(m_db, kSidePanelKey, true);
    m_inspector = readBool(m_db, kInspectorKey, true);
    m_timeline = readBool(m_db, kTimelineKey, true);
    if (m_commands)
        connect(m_commands, &CommandRegistry::triggered, this, &ShellViewModel::onCommand);
    updateScopes();
    updateChecks();
}

bool ShellViewModel::isArea(const QString& area) {
    for (const Area& a : kAreas)
        if (area == QLatin1String(a.id))
            return true;
    return false;
}

QStringList ShellViewModel::scopesFor(const QString& area) {
    if (area == QLatin1String("live"))
        return {QStringLiteral("live"), QStringLiteral("timeline")};
    if (area == QLatin1String("search") || area == QLatin1String("events"))
        return {QStringLiteral("timeline")};
    if (area == QLatin1String("health"))
        return {};
    return {QStringLiteral("list")};
}

void ShellViewModel::setCurrentArea(const QString& area) {
    if (area == m_area || !isArea(area))
        return;
    m_area = area;
    if (m_db)
        m_db->setPreference(kAreaKey, area);
    updateScopes();
    emit currentAreaChanged();
}

QString ShellViewModel::currentAreaTitle() const {
    for (const Area& a : kAreas)
        if (m_area == QLatin1String(a.id))
            return QCoreApplication::translate("Shell", a.title);
    return {};
}

QVariantList ShellViewModel::areas() const {
    QVariantList list;
    for (const Area& a : kAreas) {
        const QString command = QStringLiteral("area.") + QLatin1String(a.id);
        list.append(QVariantMap{
            {QStringLiteral("areaId"), QLatin1String(a.id)},
            {QStringLiteral("title"), QCoreApplication::translate("Shell", a.title)},
            {QStringLiteral("icon"), QLatin1String(a.icon)},
            {QStringLiteral("group"), QLatin1String(a.group)},
            {QStringLiteral("commandId"), command},
            {QStringLiteral("shortcut"), m_commands ? m_commands->shortcutText(command) : QString()},
        });
    }
    return list;
}

bool ShellViewModel::hasTimeline() const {
    return m_area == QLatin1String("live") || m_area == QLatin1String("search") ||
           m_area == QLatin1String("events");
}

void ShellViewModel::save(const QString& key, bool value) {
    if (m_db)
        m_db->setPreference(key, value ? QStringLiteral("1") : QStringLiteral("0"));
}

void ShellViewModel::setSidePanelVisible(bool v) {
    if (v == m_sidePanel)
        return;
    m_sidePanel = v;
    save(kSidePanelKey, v);
    updateChecks();
    emit sidePanelVisibleChanged();
}

void ShellViewModel::setInspectorVisible(bool v) {
    if (v == m_inspector)
        return;
    m_inspector = v;
    save(kInspectorKey, v);
    updateChecks();
    emit inspectorVisibleChanged();
}

void ShellViewModel::setTimelineVisible(bool v) {
    if (v == m_timeline)
        return;
    m_timeline = v;
    save(kTimelineKey, v);
    updateChecks();
    emit timelineVisibleChanged();
}

void ShellViewModel::setFullScreen(bool v) {
    if (v == m_fullScreen)
        return;
    m_fullScreen = v;
    updateChecks();
    emit fullScreenChanged();
}

void ShellViewModel::setModalOpen(bool v) {
    if (v == m_modalOpen)
        return;
    m_modalOpen = v;
    updateScopes();
    emit modalOpenChanged();
}

QString ShellViewModel::section(const QString& area) const { return m_sections.value(area); }

QVariantMap ShellViewModel::sections() const {
    QVariantMap map;
    for (auto it = m_sections.constBegin(); it != m_sections.constEnd(); ++it)
        map.insert(it.key(), it.value());
    return map;
}

void ShellViewModel::setSection(const QString& area, const QString& section) {
    if (!isArea(area) || this->section(area) == section)
        return;
    m_sections.insert(area, section);
    if (m_db)
        m_db->setPreference(QStringLiteral("shell/section/") + area, section);
    emit sectionsChanged();
}

void ShellViewModel::onCommand(const QString& id) {
    if (id.startsWith(QLatin1String("area."))) {
        setCurrentArea(id.mid(5));
    } else if (id == QLatin1String("view.sidePanel")) {
        setSidePanelVisible(!m_sidePanel);
    } else if (id == QLatin1String("view.inspector")) {
        setInspectorVisible(!m_inspector);
    } else if (id == QLatin1String("view.timeline")) {
        setTimelineVisible(!m_timeline);
    } else if (id == QLatin1String("view.fullScreen")) {
        setFullScreen(!m_fullScreen);
    }
}

void ShellViewModel::updateScopes() {
    if (!m_commands)
        return;
    m_commands->setActiveScopes(scopesFor(m_area));
    m_commands->setKeysPaused(m_modalOpen);
}

void ShellViewModel::updateChecks() {
    if (!m_commands)
        return;
    m_commands->setChecked(QStringLiteral("view.sidePanel"), m_sidePanel);
    m_commands->setChecked(QStringLiteral("view.inspector"), m_inspector);
    m_commands->setChecked(QStringLiteral("view.timeline"), m_timeline);
    m_commands->setChecked(QStringLiteral("view.fullScreen"), m_fullScreen);
}
