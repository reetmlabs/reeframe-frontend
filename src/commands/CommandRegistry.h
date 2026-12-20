// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QAbstractListModel>
#include <QKeySequence>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

// One action the user can take. The same command backs its toolbar button,
// its right-click menu item, its global search result, its shortcut and its
// line in the shortcut sheet, so all of them share one name, icon and key.
struct Command {
    QString id;
    QString text;
    QString icon;  // Tabler icon name, e.g. "layout-grid".
    QString scope; // Empty: anywhere. Otherwise only while that scope is active.
    QString group; // Heading in the shortcut sheet.
    QList<QKeySequence> keys;
    bool enabled = true;
    QString disabledReason;
    bool checkable = false;
    bool checked = false;
    // The shortcut sheet: a row text, the keys to show in place of `keys`
    // (each a list of key caps), and whether the command has a row of its own.
    QString sheetText;
    QList<QStringList> sheetKeys;
    bool inSheet = true;
};

// Every command of the app, as a list model for QML. Screens enable, disable
// and check commands; buttons, menus, search and the key router trigger them,
// and whoever owns the action listens to triggered().
class CommandRegistry : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QStringList activeScopes READ activeScopes WRITE setActiveScopes NOTIFY activeScopesChanged)
    // While a modal window is open its keys are its own: no shortcut fires.
    Q_PROPERTY(bool keysPaused READ keysPaused WRITE setKeysPaused NOTIFY keysPausedChanged)

  public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        TextRole,
        IconRole,
        ScopeRole,
        GroupRole,
        ShortcutRole,
        EnabledRole,
        DisabledReasonRole,
        CheckableRole,
        CheckedRole,
    };
    Q_ENUM(Role)

    // No default argument: QML must take the instance from create().
    explicit CommandRegistry(QObject* parent);
    static CommandRegistry* create(QQmlEngine*, QJSEngine*);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void add(const Command& command);
    // What the shortcut sheet shows for a command, e.g. to add double Shift.
    void setSheetKeys(const QString& id, const QList<QStringList>& keys);
    const Command* find(const QString& id) const;
    const QList<Command>& commands() const { return m_commands; }

    QStringList activeScopes() const { return m_activeScopes; }
    bool keysPaused() const { return m_keysPaused; }
    void setKeysPaused(bool paused);
    void setActiveScopes(const QStringList& scopes);
    // True when the command exists, is enabled and its scope is active.
    bool isAvailable(const QString& id) const;
    // The available command a key press stands for, or an empty string.
    QString commandForKey(const QKeySequence& key) const;

    Q_INVOKABLE bool trigger(const QString& id);
    Q_INVOKABLE void setEnabled(const QString& id, bool enabled, const QString& reason = {});
    Q_INVOKABLE void setChecked(const QString& id, bool checked);
    Q_INVOKABLE bool isEnabled(const QString& id) const;
    Q_INVOKABLE bool isChecked(const QString& id) const;
    Q_INVOKABLE QString text(const QString& id) const;
    Q_INVOKABLE QString icon(const QString& id) const;
    Q_INVOKABLE QString disabledReason(const QString& id) const;
    // The first key in the platform's own notation, e.g. "Ctrl+K".
    Q_INVOKABLE QString shortcutText(const QString& id) const;
    // The shortcut sheet: one entry per group, in the order the groups were
    // added, as {title, active, rows: [{commandId, text, keys: [[caps]]}]}.
    // A group is active when it needs no scope or its scope is active.
    Q_INVOKABLE QVariantList shortcutSheet() const;
    // "Ctrl+Shift+O" as key caps: ["Ctrl", "Shift", "O"].
    static QStringList keyCaps(const QKeySequence& key);

  signals:
    void triggered(const QString& commandId);
    void commandChanged(const QString& commandId);
    void activeScopesChanged();
    void keysPausedChanged();

  private:
    int indexOf(const QString& id) const;
    void notifyRow(int row);

    QList<Command> m_commands;
    QHash<QString, int> m_index;
    QStringList m_activeScopes;
    bool m_keysPaused = false;
};
