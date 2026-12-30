// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// Two to five options side by side, one chosen (Lanes / Thumbnails). One
// tab stop; Left and Right choose the neighbour.
FocusScope {
    id: root

    // The labels, in order.
    property var options: []
    property int currentIndex: 0
    property string accessibleName: ""

    signal activated(int index)

    implicitWidth: row.implicitWidth
    implicitHeight: Theme.controlHeight
    activeFocusOnTab: true

    Accessible.role: Accessible.PageTabList
    Accessible.name: root.accessibleName

    Keys.onLeftPressed: if (root.currentIndex > 0) root.activated(root.currentIndex - 1)
    Keys.onRightPressed: if (root.currentIndex < root.options.length - 1) root.activated(root.currentIndex + 1)

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusS
        color: Theme.bgWork
        border.color: root.activeFocus ? Theme.focus : Theme.border
        border.width: root.activeFocus ? 2 : 1
    }

    Row {
        id: row
        anchors.fill: parent
        anchors.margins: 2

        Repeater {
            model: root.options
            AbstractButton {
                id: segment
                required property int index
                required property string modelData
                objectName: "segment_" + index
                height: row.height
                width: Math.max(implicitContentWidth + Theme.spaceM * 2, Math.round(56 * Theme.scale))
                focusPolicy: Qt.NoFocus
                hoverEnabled: true
                text: modelData
                checked: index === root.currentIndex
                Accessible.role: Accessible.PageTab
                Accessible.name: modelData
                Accessible.selected: checked
                onClicked: root.activated(index)
                background: Rectangle {
                    radius: Theme.radiusS - 1
                    color: segment.checked ? Theme.accentFill
                         : segment.hovered ? Theme.bgHover : "transparent"
                }
                contentItem: Text {
                    text: segment.text
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    font.pixelSize: Theme.fontS
                    font.weight: segment.checked ? Font.DemiBold : Font.Normal
                    color: !root.enabled ? Theme.textDisabled
                         : segment.checked ? Theme.textOnAccent : Theme.textSecondary
                }
            }
        }
    }
}
