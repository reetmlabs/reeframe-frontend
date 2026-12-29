// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ShellViewModel.h"

#include <QWindow>

#include "AppDatabase.h"
#include "BackendClient.h"
#include "CommandRegistry.h"
#include "SiteManager.h"

#include <QCoreApplication>

namespace {

struct Area {
    const char* id;
    const char* title;
    const char* icon;
    const char* group;
    const char* permission; // "" when every role may use it
};

// In icon column order. "watch" areas come first, then a divider, then "setup".
constexpr Area kAreas[] = {
    {"live", QT_TRANSLATE_NOOP("Shell", "Live"), "layout-grid", "watch", "live.view"},
    {"search", QT_TRANSLATE_NOOP("Shell", "Search"), "history", "watch", "recordings.read"},
    {"events", QT_TRANSLATE_NOOP("Shell", "Events"), "bell", "watch", "events.read"},
    {"cameras", QT_TRANSLATE_NOOP("Shell", "Cameras"), "video", "setup", "cameras.read"},
    {"automation", QT_TRANSLATE_NOOP("Shell", "Automation"), "route", "setup", "pipelines.read"},
    {"sites", QT_TRANSLATE_NOOP("Shell", "Sites"), "world", "setup", ""},
    {"users", QT_TRANSLATE_NOOP("Shell", "Users and roles"), "users", "setup", "users.read"},
    {"audit", QT_TRANSLATE_NOOP("Shell", "Audit"), "shield-check", "setup", "audit.read"},
    {"health", QT_TRANSLATE_NOOP("Shell", "System health"), "activity", "setup", "health.read"},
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

QString ShellViewModel::permissionFor(const QString& area) {
    for (const Area& a : kAreas)
        if (area == QLatin1String(a.id))
            return QLatin1String(a.permission);
    return {};
}

bool ShellViewModel::isAreaAllowed(const QString& area) const {
    if (!isArea(area))
        return false;
    const QString permission = permissionFor(area);
    return !m_permissionsKnown || permission.isEmpty() || m_permissions.contains(permission);
}

void ShellViewModel::setPermissions(const QStringList& permissions, bool known) {
    if (permissions == m_permissions && known == m_permissionsKnown)
        return;
    m_permissions = permissions;
    m_permissionsKnown = known;
    updateAreaCommands();
    emit areasChanged();
    if (!isAreaAllowed(m_area)) {
        // Sites is open to every role, so there is always somewhere to go.
        for (const Area& a : kAreas) {
            if (isAreaAllowed(QLatin1String(a.id))) {
                m_area = QLatin1String(a.id);
                updateScopes();
                emit currentAreaChanged();
                break;
            }
        }
    }
}

void ShellViewModel::followSite(SiteManager* sites) {
    m_sites = sites;
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, &ShellViewModel::watchActiveClient);
    watchActiveClient();
}

void ShellViewModel::watchActiveClient() {
    BackendClient* c = m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
    if (c != m_client) {
        if (m_client)
            disconnect(m_client, nullptr, this, nullptr);
        m_client = c;
        if (m_client)
            connect(m_client, &BackendClient::permissionsChanged, this, &ShellViewModel::watchActiveClient);
    }
    setPermissions(m_client ? m_client->permissions() : QStringList(),
                   m_client && m_client->permissionsKnown());
}

void ShellViewModel::updateAreaCommands() {
    if (!m_commands)
        return;
    for (const Area& a : kAreas) {
        const QString id = QLatin1String(a.id);
        const bool allowed = isAreaAllowed(id);
        m_commands->setEnabled(QStringLiteral("area.") + id, allowed,
                               allowed ? QString()
                                       : QCoreApplication::translate("Shell", "Your role does not include %1")
                                             .arg(QCoreApplication::translate("Shell", a.title)));
    }
}

void ShellViewModel::setCurrentArea(const QString& area) {
    if (area == m_area || !isAreaAllowed(area))
        return;
    m_area = area;
    if (m_db)
        m_db->setPreference(kAreaKey, area);
    updateScopes();
    // The list commands are shared by the setup areas: each new area starts
    // from enabled, and an area that limits them does so when it opens.
    if (m_commands)
        for (const char* id : {"item.add", "item.delete", "item.rename", "item.open"})
            m_commands->setEnabled(QLatin1String(id), true);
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
    QString previousGroup;
    for (const Area& a : kAreas) {
        if (!isAreaAllowed(QLatin1String(a.id)))
            continue;
        const QString command = QStringLiteral("area.") + QLatin1String(a.id);
        // A divider where the watch areas end and the setup areas begin.
        const bool divider = previousGroup == QLatin1String("watch") && QLatin1String(a.group) == QLatin1String("setup");
        previousGroup = QLatin1String(a.group);
        list.append(QVariantMap{
            {QStringLiteral("dividerBefore"), divider},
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

void ShellViewModel::followWindow(QWindow* window) {
    if (!window)
        return;
    connect(window, &QWindow::visibilityChanged, this, [this](QWindow::Visibility v) {
        if (v == QWindow::Maximized)
            m_wasMaximized = true;
        else if (v == QWindow::Windowed)
            m_wasMaximized = false;
    });
    connect(this, &ShellViewModel::fullScreenChanged, window, [this, window] {
        const bool shown = window->visibility() == QWindow::FullScreen;
        if (m_fullScreen && !shown)
            window->showFullScreen();
        else if (!m_fullScreen && shown)
            m_wasMaximized ? window->showMaximized() : window->showNormal();
    });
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
