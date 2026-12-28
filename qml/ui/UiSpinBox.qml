// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// A number field with − and + buttons, in the theme's colours.
SpinBox {
    id: root

    implicitHeight: Theme.controlHeight
    implicitWidth: 120 * Theme.scale
    font.pixelSize: Theme.fontM
    editable: true

    background: Rectangle {
        radius: Theme.radiusS
        color: root.enabled ? Theme.bgWork : Theme.bgPanel
        border.color: root.activeFocus ? Theme.focus : Theme.border
        border.width: root.activeFocus ? 2 : 1
    }

    contentItem: TextInput {
        text: root.displayText
        font: root.font
        color: root.enabled ? Theme.textPrimary : Theme.textDisabled
        selectionColor: Theme.accent
        horizontalAlignment: Qt.AlignHCenter
        verticalAlignment: Qt.AlignVCenter
        readOnly: !root.editable
        validator: root.validator
        inputMethodHints: Qt.ImhDigitsOnly
    }

    component Step: Item {
        id: step
        property bool pressed
        property string iconName
        implicitWidth: root.height
        implicitHeight: root.height
        TblIcon {
            anchors.centerIn: parent
            source: "qrc:/tb/" + step.iconName + ".svg"
            size: Theme.iconS - 2
            color: root.enabled ? (step.pressed ? Theme.accent : Theme.textSecondary) : Theme.textDisabled
        }
    }

    down.indicator: Step { x: 0; height: root.height; pressed: root.down.pressed; iconName: "minus" }
    up.indicator: Step { x: root.width - width; height: root.height; pressed: root.up.pressed; iconName: "plus" }
}
