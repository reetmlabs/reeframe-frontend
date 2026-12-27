// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// One area in the icon column: icon only, name and shortcut in the tooltip,
// a bar on the left while the area is open, and an optional count badge.
AbstractButton {
    id: root

    property string iconName: ""
    property string shortcut: ""
    property bool current: false
    property int badge: 0

    checkable: false
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    implicitWidth: Theme.railWidth
    implicitHeight: Theme.railWidth - Theme.spaceXs

    Accessible.role: Accessible.PageTab
    Accessible.name: text
    Accessible.selected: current

    background: Item {
        Rectangle {
            anchors.centerIn: parent
            width: Theme.railWidth - Theme.spaceS
            height: width
            radius: Theme.radiusM
            color: root.current ? Theme.bgSelected
                 : root.hovered || root.down ? Theme.bgHover : "transparent"
            border.width: root.visualFocus ? 2 : 0
            border.color: Theme.focus
        }

        Rectangle {
            visible: root.current
            width: 2
            height: Theme.iconL + Theme.spaceS
            radius: 1
            color: Theme.accent
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
        }
    }

    contentItem: Item {
        TblIcon {
            anchors.centerIn: parent
            source: root.iconName.length > 0 ? "qrc:/tb/" + root.iconName + ".svg" : ""
            size: Theme.iconL
            color: root.current ? Theme.accent : root.hovered ? Theme.textPrimary : Theme.textSecondary
        }

        Rectangle {
            visible: root.badge > 0
            x: parent.width / 2 + Theme.spaceXs
            y: Theme.spaceXs
            height: Theme.fontXs + 4
            width: Math.max(height, badgeText.implicitWidth + Theme.spaceXs * 2)
            radius: height / 2
            color: Theme.danger

            Text {
                id: badgeText
                anchors.centerIn: parent
                text: root.badge > 99 ? "99+" : root.badge
                font.pixelSize: Theme.fontXs - 1
                font.weight: Font.DemiBold
                color: Theme.textOnAccent
            }
        }
    }

    UiToolTip {
        visible: root.hovered
        x: root.width + Theme.spaceXs
        y: (root.height - height) / 2
        text: root.shortcut.length > 0 ? root.text + "  " + root.shortcut : root.text
    }
}
