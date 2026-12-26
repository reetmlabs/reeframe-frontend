// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// An active filter: its text and, when removable, an x that removes it
// (also Delete or Backspace while it has focus).
AbstractButton {
    id: root

    property bool removable: true
    // Delete and Backspace remove the chip rather than run a command.
    readonly property var ownKeys: [Qt.Key_Delete, Qt.Key_Backspace]

    signal removed()

    implicitHeight: Math.round(24 * Theme.scale)
    implicitWidth: label.implicitWidth + Theme.spaceS * 2 + (root.removable ? close.width + Theme.spaceXs : 0)
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true

    Accessible.role: Accessible.Button
    Accessible.name: root.text
    Accessible.description: root.removable ? qsTr("Press Delete to remove") : ""

    Keys.onPressed: (event) => {
        if ((event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) && root.removable) {
            root.removed()
            event.accepted = true
        }
    }

    background: Rectangle {
        radius: height / 2
        color: root.hovered ? Theme.bgHover : Theme.bgSelected
        border.color: root.activeFocus ? Theme.focus : Theme.border
        border.width: root.activeFocus ? 2 : 1
    }

    contentItem: Item {
        Text {
            id: label
            anchors { left: parent.left; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
            text: root.text
            font.pixelSize: Theme.fontS
            color: root.enabled ? Theme.textPrimary : Theme.textDisabled
        }
        AbstractButton {
            id: close
            objectName: "chipRemove"
            visible: root.removable
            anchors { right: parent.right; rightMargin: Theme.spaceXs; verticalCenter: parent.verticalCenter }
            width: Math.round(16 * Theme.scale)
            height: width
            focusPolicy: Qt.NoFocus
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Remove %1").arg(root.text)
            onClicked: root.removed()
            TblIcon {
                anchors.centerIn: parent
                source: "qrc:/tb/x.svg"
                size: Theme.iconS - 4
                color: close.hovered ? Theme.textPrimary : Theme.textSecondary
            }
        }
    }
}
