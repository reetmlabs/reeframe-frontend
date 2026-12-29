// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "CommandAction.h"

#include "CommandRegistry.h"
#include "QmlInstance.h"

CommandAction::CommandAction(QObject* parent) : QObject(parent) {
    m_registry = QmlInstance<CommandRegistry>::get();
    connectRegistry();
}

CommandAction::CommandAction(CommandRegistry* registry, const QString& commandId, QObject* parent)
    : QObject(parent), m_registry(registry), m_id(commandId) {
    connectRegistry();
}

void CommandAction::connectRegistry() {
    if (!m_registry)
        return;
    connect(m_registry, &CommandRegistry::commandChanged, this, [this](const QString& id) {
        if (id == m_id)
            emit changed();
    });
    connect(m_registry, &CommandRegistry::triggered, this, [this](const QString& id) {
        if (id == m_id)
            emit triggered();
    });
    // Scopes decide whether a command can run right now.
    connect(m_registry, &CommandRegistry::activeScopesChanged, this, &CommandAction::changed);
}

CommandRegistry* CommandAction::registry() const { return m_registry; }

void CommandAction::setCommandId(const QString& id) {
    if (id == m_id)
        return;
    m_id = id;
    emit commandIdChanged();
    emit changed();
}

QString CommandAction::text() const { return registry() ? registry()->text(m_id) : QString(); }
QString CommandAction::icon() const { return registry() ? registry()->icon(m_id) : QString(); }

QString CommandAction::iconSource() const {
    const QString name = icon();
    return name.isEmpty() ? QString() : QStringLiteral("qrc:/tb/%1.svg").arg(name);
}

QString CommandAction::shortcut() const {
    return registry() ? registry()->shortcutText(m_id) : QString();
}

QString CommandAction::toolTip() const {
    const QString reason = disabledReason();
    if (!reason.isEmpty())
        return reason;
    const QString key = shortcut();
    return key.isEmpty() ? text() : text() + QStringLiteral("  ") + key;
}

bool CommandAction::enabled() const { return registry() && registry()->isEnabled(m_id); }
bool CommandAction::available() const { return registry() && registry()->isAvailable(m_id); }

QString CommandAction::disabledReason() const {
    return registry() ? registry()->disabledReason(m_id) : QString();
}

bool CommandAction::checkable() const {
    const Command* c = registry() ? registry()->find(m_id) : nullptr;
    return c && c->checkable;
}

bool CommandAction::checked() const { return registry() && registry()->isChecked(m_id); }

bool CommandAction::trigger() { return registry() && registry()->trigger(m_id); }
