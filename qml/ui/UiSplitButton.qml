// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// A toolbar button for one command with a chevron beside it that opens a
// menu of related commands (Save / Save as). A dot on the icon marks a
// pending state, such as unsaved changes.
Row {
    id: root

    required property CommandAction command
    property UiMenu menu: null
    property bool showDot: false
    property string menuName: qsTr("More")

    spacing: 0

    ToolbarButton {
        id: main
        objectName: root.objectName + "Main"
        command: root.command
        Accessible.description: root.showDot ? qsTr("Unsaved changes") : root.command.toolTip

        Rectangle {
            visible: root.showDot
            x: parent.width - width - 4
            y: 4
            width: 6
            height: 6
            radius: 3
            color: Theme.accent
        }
    }

    AbstractButton {
        id: chevron
        objectName: root.objectName + "Menu"
        implicitWidth: Math.round(16 * Theme.scale)
        implicitHeight: Theme.controlHeight
        focusPolicy: Qt.TabFocus
        hoverEnabled: true
        text: root.menuName
        Accessible.role: Accessible.ButtonMenu
        Accessible.name: text
        onClicked: if (root.menu) root.menu.popup(main, 0, main.height)

        background: Rectangle {
            radius: Theme.radiusS
            color: chevron.down || chevron.hovered ? Theme.bgHover : "transparent"
            border.width: chevron.visualFocus ? 2 : 0
            border.color: Theme.focus
        }
        contentItem: Item {
            TblIcon {
                anchors.centerIn: parent
                source: "qrc:/tb/chevron-down.svg"
                size: Theme.iconS - 2
                color: chevron.hovered ? Theme.textPrimary : Theme.textSecondary
            }
        }
    }
}
