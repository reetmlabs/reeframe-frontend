// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// A site's badge: a square swatch in the site's colour and its short code
// ("HQ"). Square so it never reads as a round status dot; the code names the
// site, the colour only helps.
Rectangle {
    id: root

    property string code: ""
    property color swatch: Theme.textTertiary
    property int size: 16

    implicitWidth: codeText.implicitWidth + root.size * 0.5
    implicitHeight: root.size
    radius: 2
    color: Qt.rgba(root.swatch.r, root.swatch.g, root.swatch.b, 0.22)
    border.color: root.swatch
    border.width: 1
    Accessible.ignored: true

    Text {
        id: codeText
        anchors.centerIn: parent
        text: root.code
        font.pixelSize: Math.max(8, Math.round(root.size * 0.62))
        font.weight: Font.DemiBold
        font.letterSpacing: 0.4
        color: Theme.textPrimary
    }
}
