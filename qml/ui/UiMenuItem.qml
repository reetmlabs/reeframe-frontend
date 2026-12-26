// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// One menu row: icon, text, shortcut on the right, a check for checkable
// items and an arrow for submenus. A disabled row says why in its tooltip.
MenuItem {
    id: root

    property string iconName: ""
    property string shortcut: ""
    property string disabledReason: ""
    property bool danger: false

    implicitHeight: Math.round(30 * Theme.scale)
    leftPadding: Theme.spaceS
    rightPadding: Theme.spaceS
    hoverEnabled: true

    Accessible.role: Accessible.MenuItem
    Accessible.name: text
    Accessible.description: enabled ? shortcut : disabledReason

    arrow: TblIcon {
        x: root.width - width - Theme.spaceS
        anchors.verticalCenter: parent.verticalCenter
        visible: root.subMenu !== null
        source: "qrc:/tb/chevron-right.svg"
        size: Theme.iconS
        color: Theme.textSecondary
    }

    indicator: Item {}

    contentItem: Item {
        implicitWidth: row.implicitWidth + (keys.visible ? keys.implicitWidth + Theme.spaceL : 0)
                       + (root.subMenu ? Theme.iconS + Theme.spaceS : 0)
        Row {
            id: row
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.spaceS
            TblIcon {
                anchors.verticalCenter: parent.verticalCenter
                source: root.checkable ? (root.checked ? "qrc:/tb/check.svg" : "")
                      : root.iconName.length > 0 ? "qrc:/tb/" + root.iconName + ".svg" : ""
                size: Theme.iconS
                color: label.color
            }
            Text {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                text: root.text
                font: root.font
                color: !root.enabled ? Theme.textDisabled
                     : root.danger ? Theme.danger : Theme.textPrimary
            }
        }
        Keycap {
            id: keys
            anchors.right: parent.right
            anchors.rightMargin: root.subMenu ? Theme.iconS + Theme.spaceS : 0
            anchors.verticalCenter: parent.verticalCenter
            visible: root.shortcut.length > 0
            text: root.shortcut
            opacity: root.enabled ? 1 : 0.5
        }
    }

    background: Rectangle {
        radius: Theme.radiusS
        color: root.highlighted && root.enabled ? Theme.bgSelected : "transparent"
    }

    UiToolTip {
        visible: root.hovered && !root.enabled && root.disabledReason.length > 0
        text: root.disabledReason
    }
}
