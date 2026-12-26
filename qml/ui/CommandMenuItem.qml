// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// A menu row for one command: its name, icon, shortcut, checked state and
// the reason it is disabled all come from the command registry.
UiMenuItem {
    id: root

    required property string commandId

    CommandAction { id: action; commandId: root.commandId }

    text: action.text
    iconName: action.icon
    shortcut: action.shortcut
    enabled: action.available
    disabledReason: action.disabledReason
    checkable: action.checkable
    checked: action.checked
    onTriggered: action.trigger()
}
