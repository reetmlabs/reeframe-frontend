// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// The app's button: primary (accent fill), secondary (outline), ghost or
// danger, with an optional icon. Without text it is icon-only and its
// tooltip shows the accessible name.
AbstractButton {
    id: root

    property string variant: "secondary"
    property string iconName: ""
    property string toolTip: ""
    // Text starts at the left edge, for buttons in a list.
    property bool leftAligned: false
    // Shows checked as an on/off state (bind checked; a click doesn't flip it).
    property bool toggle: false

    readonly property bool iconOnly: text.length === 0
    readonly property bool primary: variant === "primary"
    readonly property bool danger: variant === "danger"

    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    implicitHeight: Theme.controlHeight
    implicitWidth: iconOnly ? implicitHeight
                            : content.implicitWidth + Theme.spaceM * 2

    Accessible.role: Accessible.Button
    Accessible.name: iconOnly ? toolTip : text
    Accessible.description: iconOnly ? "" : toolTip
    Accessible.checkable: toggle
    Accessible.checked: checked

    Keys.onReturnPressed: root.clicked()
    Keys.onEnterPressed: root.clicked()

    background: Rectangle {
        radius: Theme.radiusS
        color: !root.enabled ? "transparent"
             : root.primary ? (root.down ? Qt.darker(Theme.accentFill, 1.15)
                             : root.hovered ? Qt.lighter(Theme.accentFill, 1.08) : Theme.accentFill)
             : root.danger && (root.hovered || root.down) ? Theme.dangerSoft
             : root.down || root.checked ? Theme.bgSelected
             : root.hovered ? Theme.bgHover : "transparent"
        border.width: root.visualFocus ? 2 : root.variant === "secondary" || root.danger ? 1 : 0
        border.color: root.visualFocus ? Theme.focus
                    : root.danger ? Theme.danger : Theme.borderStrong
        opacity: root.enabled ? 1 : 0.5
    }

    contentItem: Item {
        Row {
            id: content
            x: root.leftAligned ? Theme.spaceS : Math.round((parent.width - width) / 2)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.spaceXs + 2

            TblIcon {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.iconName.length > 0
                source: visible ? "qrc:/tb/" + root.iconName + ".svg" : ""
                size: Theme.iconS
                color: label.color
            }

            Text {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                visible: !root.iconOnly
                text: root.text
                font.pixelSize: Theme.fontS
                font.weight: root.primary ? Font.DemiBold : Font.Normal
                color: !root.enabled ? Theme.textDisabled
                     : root.primary ? Theme.textOnAccent
                     : root.danger ? Theme.danger
                     : root.checked ? Theme.accent : Theme.textPrimary
            }
        }
    }

    UiToolTip {
        visible: root.hovered && root.toolTip.length > 0
        text: root.toolTip
    }
}
