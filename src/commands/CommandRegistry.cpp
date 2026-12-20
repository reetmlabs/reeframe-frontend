// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "CommandRegistry.h"

#include "QmlInstance.h"

CommandRegistry::CommandRegistry(QObject* parent) : QAbstractListModel(parent) {}

CommandRegistry* CommandRegistry::create(QQmlEngine*, QJSEngine*) {
    return QmlInstance<CommandRegistry>::get();
}

int CommandRegistry::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_commands.size());
}

QVariant CommandRegistry::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_commands.size())
        return {};
    const Command& c = m_commands.at(index.row());
    switch (role) {
    case IdRole:
        return c.id;
    case Qt::DisplayRole:
    case TextRole:
        return c.text;
    case IconRole:
        return c.icon;
    case ScopeRole:
        return c.scope;
    case GroupRole:
        return c.group;
    case ShortcutRole:
        return shortcutText(c.id);
    case EnabledRole:
        return c.enabled;
    case DisabledReasonRole:
        return c.disabledReason;
    case CheckableRole:
        return c.checkable;
    case CheckedRole:
        return c.checked;
    }
    return {};
}

QHash<int, QByteArray> CommandRegistry::roleNames() const {
    return {{IdRole, "commandId"},
            {TextRole, "text"},
            {IconRole, "icon"},
            {ScopeRole, "scope"},
            {GroupRole, "group"},
            {ShortcutRole, "shortcut"},
            {EnabledRole, "enabled"},
            {DisabledReasonRole, "disabledReason"},
            {CheckableRole, "checkable"},
            {CheckedRole, "checked"}};
}

void CommandRegistry::add(const Command& command) {
    if (m_index.contains(command.id))
        return;
    const int row = int(m_commands.size());
    beginInsertRows({}, row, row);
    m_commands.append(command);
    m_index.insert(command.id, row);
    endInsertRows();
}

const Command* CommandRegistry::find(const QString& id) const {
    const int row = indexOf(id);
    return row < 0 ? nullptr : &m_commands.at(row);
}

int CommandRegistry::indexOf(const QString& id) const { return m_index.value(id, -1); }

void CommandRegistry::notifyRow(int row) {
    const QModelIndex i = index(row);
    emit dataChanged(i, i);
    emit commandChanged(m_commands.at(row).id);
}

void CommandRegistry::setActiveScopes(const QStringList& scopes) {
    if (scopes == m_activeScopes)
        return;
    m_activeScopes = scopes;
    emit activeScopesChanged();
}

bool CommandRegistry::isAvailable(const QString& id) const {
    const Command* c = find(id);
    return c && c->enabled && (c->scope.isEmpty() || m_activeScopes.contains(c->scope));
}

QString CommandRegistry::commandForKey(const QKeySequence& key) const {
    if (m_keysPaused)
        return {};
    // A scoped command wins over a global one with the same key.
    QString global;
    for (const Command& c : m_commands) {
        if (!c.keys.contains(key) || !isAvailable(c.id))
            continue;
        if (!c.scope.isEmpty())
            return c.id;
        if (global.isEmpty())
            global = c.id;
    }
    return global;
}

bool CommandRegistry::trigger(const QString& id) {
    if (!isAvailable(id))
        return false;
    emit triggered(id);
    return true;
}

void CommandRegistry::setEnabled(const QString& id, bool enabled, const QString& reason) {
    const int row = indexOf(id);
    if (row < 0)
        return;
    Command& c = m_commands[row];
    const QString newReason = enabled ? QString() : reason;
    if (c.enabled == enabled && c.disabledReason == newReason)
        return;
    c.enabled = enabled;
    c.disabledReason = newReason;
    notifyRow(row);
}

void CommandRegistry::setChecked(const QString& id, bool checked) {
    const int row = indexOf(id);
    if (row < 0 || m_commands[row].checked == checked)
        return;
    m_commands[row].checked = checked;
    notifyRow(row);
}

bool CommandRegistry::isEnabled(const QString& id) const {
    const Command* c = find(id);
    return c && c->enabled;
}

bool CommandRegistry::isChecked(const QString& id) const {
    const Command* c = find(id);
    return c && c->checked;
}

QString CommandRegistry::text(const QString& id) const {
    const Command* c = find(id);
    return c ? c->text : QString();
}

QString CommandRegistry::icon(const QString& id) const {
    const Command* c = find(id);
    return c ? c->icon : QString();
}

QString CommandRegistry::disabledReason(const QString& id) const {
    const Command* c = find(id);
    return c ? c->disabledReason : QString();
}

QString CommandRegistry::shortcutText(const QString& id) const {
    const Command* c = find(id);
    if (!c || c->keys.isEmpty())
        return {};
    return c->keys.first().toString(QKeySequence::NativeText);
}

QStringList CommandRegistry::keyCaps(const QKeySequence& key) {
    QString text = key.toString(QKeySequence::NativeText);
    QStringList caps;
    // A trailing "+" is the plus key itself, as in "Ctrl++".
    const bool plusKey = text.endsWith(QLatin1String("++")) || text == QLatin1String("+");
    if (plusKey)
        text.chop(text == QLatin1String("+") ? 1 : 2);
    if (!text.isEmpty())
        caps = text.split(QLatin1Char('+'));
    if (plusKey)
        caps << QStringLiteral("+");
    return caps;
}

QVariantList CommandRegistry::shortcutSheet() const {
    QStringList order;
    QHash<QString, QVariantList> rows;
    QHash<QString, bool> active;
    for (const Command& c : m_commands) {
        if (!c.inSheet || (c.keys.isEmpty() && c.sheetKeys.isEmpty()))
            continue;
        if (!rows.contains(c.group)) {
            order << c.group;
            active[c.group] = c.scope.isEmpty() || m_activeScopes.contains(c.scope);
        }
        QVariantList keys;
        if (c.sheetKeys.isEmpty()) {
            for (const QKeySequence& k : c.keys)
                keys << keyCaps(k);
        } else {
            for (const QStringList& caps : c.sheetKeys)
                keys << caps;
        }
        rows[c.group] << QVariantMap{
            {QStringLiteral("commandId"), c.id},
            {QStringLiteral("text"), c.sheetText.isEmpty() ? c.text : c.sheetText},
            {QStringLiteral("keys"), keys},
        };
    }
    QVariantList sheet;
    for (const QString& group : order)
        sheet << QVariantMap{
            {QStringLiteral("title"), group},
            {QStringLiteral("active"), active.value(group)},
            {QStringLiteral("rows"), rows.value(group)},
        };
    return sheet;
}

void CommandRegistry::setSheetKeys(const QString& id, const QList<QStringList>& keys) {
    const int row = indexOf(id);
    if (row >= 0)
        m_commands[row].sheetKeys = keys;
}

void CommandRegistry::setKeysPaused(bool paused) {
    if (paused == m_keysPaused)
        return;
    m_keysPaused = paused;
    emit keysPausedChanged();
}
