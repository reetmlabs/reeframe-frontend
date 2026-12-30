// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// A toolbar button for one command: its icon, name, checked state and
// tooltip ("Inspector  Ctrl+I") all come from the command.
AbstractButton {
    id: root

    // Either a command, or a plain button with an icon name and a text.
    property CommandAction command: null
    property string iconName: ""
    property bool showText: false
    property int iconSize: Theme.iconM

    text: command ? command.text : ""
    enabled: command === null || command.available
    checked: command !== null && command.checked
    focusPolicy: Qt.TabFocus
    hoverEnabled: true

    implicitHeight: Theme.controlHeight
    implicitWidth: showText ? content.implicitWidth + Theme.spaceS * 2 : Theme.controlHeight

    Accessible.role: Accessible.Button
    Accessible.name: text
    Accessible.description: command ? command.toolTip : ""
    Accessible.checkable: command !== null && command.checkable
    Accessible.checked: checked

    onClicked: if (command) command.trigger()

    background: Rectangle {
        radius: Theme.radiusS
        color: root.checked ? Theme.bgSelected
             : root.down || root.hovered ? Theme.bgHover : "transparent"
        border.width: root.visualFocus ? 2 : 0
        border.color: Theme.focus
    }

    contentItem: Item {
        Row {
            id: content
            anchors.centerIn: parent
            spacing: Theme.spaceXs + 2

            TblIcon {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.iconSize > 0
                source: root.command ? root.command.iconSource
                      : root.iconName.length > 0 ? "qrc:/tb/" + root.iconName + ".svg" : ""
                size: root.iconSize
                color: !root.enabled ? Theme.textDisabled
                     : root.checked ? Theme.accent
                     : root.hovered ? Theme.textPrimary : Theme.textSecondary
            }

            Text {
                visible: root.showText
                anchors.verticalCenter: parent.verticalCenter
                text: root.text
                font.pixelSize: Theme.fontS
                color: !root.enabled ? Theme.textDisabled
                     : root.checked ? Theme.accent : Theme.textSecondary
            }
        }
    }

    UiToolTip {
        visible: root.hovered && text.length > 0
        text: root.command ? root.command.toolTip : root.text
    }
}
