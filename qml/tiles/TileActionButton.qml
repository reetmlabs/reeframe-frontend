// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// An icon button in a camera tile's action row. Drawn light on the dark
// action row in every theme, since it sits on video.
AbstractButton {
    id: root

    property string iconName: ""
    property bool active: false

    implicitWidth: 24
    implicitHeight: 24
    focusPolicy: Qt.TabFocus
    hoverEnabled: true

    Accessible.role: Accessible.Button
    Accessible.name: text

    background: Rectangle {
        radius: Theme.radiusS
        color: root.down || root.hovered ? Qt.rgba(1, 1, 1, 0.16) : "transparent"
        border.width: root.visualFocus ? 2 : 0
        border.color: Theme.focus
    }

    contentItem: Item {
        TblIcon {
            anchors.centerIn: parent
            source: "qrc:/tb/" + root.iconName + ".svg"
            size: 16
            color: root.active ? Theme.danger : "white"
        }
    }

    UiToolTip {
        visible: root.hovered
        text: root.text
    }
}
