// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// An area that has no screen yet.
AreaLayout {
    id: root

    property string iconName: ""
    property string title: ""
    property string message: ""

    Rectangle {
        anchors.fill: parent
        color: Theme.bgWork

        Column {
            anchors.centerIn: parent
            spacing: Theme.spaceS

            TblIcon {
                anchors.horizontalCenter: parent.horizontalCenter
                source: root.iconName.length > 0 ? "qrc:/tb/" + root.iconName + ".svg" : ""
                size: Theme.space2xl
                color: Theme.textTertiary
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.title
                font.pixelSize: Theme.fontL
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Accessible.role: Accessible.Heading
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.message
                font.pixelSize: Theme.fontM
                color: Theme.textSecondary
            }
        }
    }
}
