// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// A key or key combination as printed in menus, tooltips and the shortcut
// sheet, e.g. "Ctrl+K".
Rectangle {
    id: root

    property alias text: label.text

    implicitWidth: label.implicitWidth + Theme.spaceXs * 2 + 2
    implicitHeight: label.implicitHeight + 2
    radius: Theme.radiusS - 1
    color: "transparent"
    border.color: Theme.borderStrong

    Text {
        id: label
        anchors.centerIn: parent
        font.pixelSize: Theme.fontXs
        font.family: Theme.fontFamily
        color: Theme.textTertiary
    }
}
