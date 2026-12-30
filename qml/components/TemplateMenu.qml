// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick

import "../ui"

// The grid templates of a matrix: the main toolbar's menu follows LiveLayout,
// a floating window's menu its own matrix.
UiMenu {
    id: menu

    property MatrixEntry matrix: null

    visible: menu.matrix ? menu.matrix.templateMenuOpen : LiveLayout.templateMenuOpen
    onClosed: menu.matrix ? menu.matrix.templateMenuOpen = false : LiveLayout.templateMenuOpen = false

    Repeater {
        model: menu.matrix ? menu.matrix.templates : LiveLayout.templates
        UiMenuItem {
            required property var modelData
            objectName: (menu.matrix ? "floatTemplate_" : "template_") + modelData.id
            text: modelData.label
            checkable: true
            checked: modelData.current
            onTriggered: menu.matrix ? menu.matrix.applyTemplate(modelData.id) : LiveLayout.applyTemplate(modelData.id)
        }
    }
}
