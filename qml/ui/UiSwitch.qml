// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// An on / off setting with its label on the left, as in the inspector.
Switch {
    id: root

    implicitHeight: Theme.controlHeight
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.CheckBox
    Accessible.name: root.text
    Accessible.checked: root.checked

    contentItem: Text {
        text: root.text
        rightPadding: track.width + Theme.spaceS
        verticalAlignment: Text.AlignVCenter
        font.pixelSize: Theme.fontS
        color: root.enabled ? Theme.textPrimary : Theme.textDisabled
        elide: Text.ElideRight
    }

    indicator: Rectangle {
        id: track
        x: root.width - width - root.rightPadding
        y: (root.height - height) / 2
        width: Math.round(32 * Theme.scale)
        height: Math.round(18 * Theme.scale)
        radius: height / 2
        color: root.checked ? (root.enabled ? Theme.accent : Theme.textDisabled) : Theme.border
        border.color: root.activeFocus ? Theme.focus : "transparent"
        border.width: 2
        Rectangle {
            x: root.checked ? parent.width - width - 3 : 3
            anchors.verticalCenter: parent.verticalCenter
            width: parent.height - 6
            height: width
            radius: width / 2
            color: Theme.bgRaised
        }
    }
}
