// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class AppDatabase;
class QWindow;
class BackendClient;
class CommandRegistry;
class SiteManager;

// The main window's state: which area is shown, which of the side panel,
// inspector and timeline are open, and whether the window is full screen.
// It runs the area and view commands and tells the command registry which
// commands the current area offers. The choices are kept between runs.
class ShellViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Shell)
    QML_SINGLETON
    Q_PROPERTY(QString currentArea READ currentArea WRITE setCurrentArea NOTIFY currentAreaChanged)
    Q_PROPERTY(QString currentAreaTitle READ currentAreaTitle NOTIFY currentAreaChanged)
    // The areas the user's permissions allow, in icon column order.
    Q_PROPERTY(QVariantList areas READ areas NOTIFY areasChanged)
    // Area id to its open section, for bindings: Shell.sections.automation
    Q_PROPERTY(QVariantMap sections READ sections NOTIFY sectionsChanged)
    Q_PROPERTY(bool hasTimeline READ hasTimeline NOTIFY currentAreaChanged)
    Q_PROPERTY(bool sidePanelVisible READ sidePanelVisible WRITE setSidePanelVisible NOTIFY sidePanelVisibleChanged)
    Q_PROPERTY(bool inspectorVisible READ inspectorVisible WRITE setInspectorVisible NOTIFY inspectorVisibleChanged)
    Q_PROPERTY(bool timelineVisible READ timelineVisible WRITE setTimelineVisible NOTIFY timelineVisibleChanged)
    Q_PROPERTY(bool fullScreen READ fullScreen WRITE setFullScreen NOTIFY fullScreenChanged)
    // True while a dialog or popup holds the keyboard. Area commands pause.
    Q_PROPERTY(bool modalOpen READ modalOpen WRITE setModalOpen NOTIFY modalOpenChanged)

  public:
    static ShellViewModel* create(QQmlEngine*, QJSEngine*) { return QmlInstance<ShellViewModel>::get(); }

    ShellViewModel(AppDatabase* db, CommandRegistry* commands, QObject* parent = nullptr);

    QString currentArea() const { return m_area; }
    void setCurrentArea(const QString& area);
    QString currentAreaTitle() const;
    QVariantList areas() const;
    bool hasTimeline() const;

    bool sidePanelVisible() const { return m_sidePanel; }
    void setSidePanelVisible(bool v);
    bool inspectorVisible() const { return m_inspector; }
    void setInspectorVisible(bool v);
    bool timelineVisible() const { return m_timeline; }
    void setTimelineVisible(bool v);
    bool fullScreen() const { return m_fullScreen; }
    void setFullScreen(bool v);
    bool modalOpen() const { return m_modalOpen; }
    void setModalOpen(bool v);

    // The commands an area offers besides the global ones.
    static QStringList scopesFor(const QString& area);
    static bool isArea(const QString& area);
    // The permission an area needs, or "" when everyone may use it.
    static QString permissionFor(const QString& area);
    // Hides the areas these permissions don't cover. Unknown permissions
    // (known false) hide nothing: the server still refuses what isn't allowed.
    void setPermissions(const QStringList& permissions, bool known);
    // Follows the permissions of the active site's signed-in user.
    void followSite(SiteManager* sites);
    Q_INVOKABLE bool isAreaAllowed(const QString& area) const;

    // The section an area shows, such as "pipelines" in Automation. Kept
    // between runs.
    Q_INVOKABLE QString section(const QString& area) const;
    QVariantMap sections() const;
    Q_INVOKABLE void setSection(const QString& area, const QString& section);

    // Puts the window in and out of full screen as fullScreen changes,
    // back to maximized if it was maximized before.
    Q_INVOKABLE void followWindow(QWindow* window);

  signals:
    void sectionsChanged();
    void currentAreaChanged();
    void sidePanelVisibleChanged();
    void inspectorVisibleChanged();
    void timelineVisibleChanged();
    void fullScreenChanged();
    void modalOpenChanged();
    void areasChanged();

  private:
    void onCommand(const QString& id);
    void updateScopes();
    void updateChecks();
    void save(const QString& key, bool value);
    void updateAreaCommands();
    void watchActiveClient();

    AppDatabase* m_db;
    CommandRegistry* m_commands;
    QString m_area = QStringLiteral("live");
    bool m_sidePanel = true;
    bool m_inspector = true;
    bool m_timeline = true;
    bool m_fullScreen = false;
    bool m_wasMaximized = false;
    bool m_modalOpen = false;
    QHash<QString, QString> m_sections;
    QStringList m_permissions;
    bool m_permissionsKnown = false;
    QPointer<SiteManager> m_sites;
    QPointer<BackendClient> m_client;
};
