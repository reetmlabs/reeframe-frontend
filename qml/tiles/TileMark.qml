// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// A status mark on a camera tile: an icon and a short text on a dark chip,
// readable on any video.
Rectangle {
    id: root

    property string iconName: ""
    property string text: ""
    property color textColor: "white"

    width: row.implicitWidth + Theme.spaceS
    height: 16
    radius: Theme.radiusS
    color: Qt.rgba(0, 0, 0, 0.6)
    Accessible.role: Accessible.StaticText
    Accessible.name: root.text

    Row {
        id: row
        anchors.centerIn: parent
        spacing: Theme.spaceXs

        TblIcon {
            anchors.verticalCenter: parent.verticalCenter
            source: "qrc:/tb/" + root.iconName + ".svg"
            size: 12
            color: root.textColor
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            font.pixelSize: Theme.fontXs
            font.features: { "tnum": 1 }
            color: root.textColor
        }
    }
}
