// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick

import "../ui"

// The grid templates of the Live profile. The main toolbar and the floating
// window's toolbar each have one; floating picks which open flag it follows.
UiMenu {
    id: menu

    property bool floating: false

    visible: floating ? LiveLayout.floatTemplateMenuOpen : LiveLayout.templateMenuOpen
    onClosed: floating ? LiveLayout.floatTemplateMenuOpen = false : LiveLayout.templateMenuOpen = false

    Repeater {
        model: LiveLayout.templates
        UiMenuItem {
            required property var modelData
            objectName: (menu.floating ? "floatTemplate_" : "template_") + modelData.id
            text: modelData.label
            checkable: true
            checked: modelData.current
            onTriggered: LiveLayout.applyTemplate(modelData.id)
        }
    }
}
