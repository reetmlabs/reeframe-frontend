// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// A bundled SVG icon in one color, drawn once and cached by IconProvider.
Item {
    id: root

    property string source: ""
    property color color: Theme.textPrimary
    property int size: 16

    width: size
    height: size

    Image {
        anchors.fill: parent
        sourceSize: Qt.size(root.size * Screen.devicePixelRatio, root.size * Screen.devicePixelRatio)
        source: root.source.length > 0
            ? "image://icon/" + root.source.replace("qrc:/", "") + "@" + root.color.toString().slice(1)
            : ""
    }
}
