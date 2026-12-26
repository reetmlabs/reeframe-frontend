// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// A message across the top of an area: info, warning or error, with an
// optional action and close. For states that last (connection lost, a
// replica that is read-only), not for one-off news (that is a toast).
Rectangle {
    id: root

    // info, warning or error.
    property string kind: "info"
    property string text: ""
    property string actionText: ""
    property bool closable: true

    signal actionClicked()
    signal closed()

    readonly property color tint: root.kind === "error" ? Theme.danger
                                : root.kind === "warning" ? Theme.warning : Theme.accent

    visible: text.length > 0
    implicitHeight: visible ? Math.max(Theme.controlHeight + Theme.spaceS, label.implicitHeight + Theme.spaceS * 2) : 0
    color: root.kind === "error" ? Theme.dangerSoft
         : root.kind === "warning" ? Theme.warningSoft : Theme.bgSelected

    Accessible.role: Accessible.AlertMessage
    Accessible.name: root.text

    Rectangle {
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: 3
        color: root.tint
    }

    TblIcon {
        id: icon
        anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
        source: root.kind === "error" ? "qrc:/tb/alert-circle.svg"
              : root.kind === "warning" ? "qrc:/tb/alert-triangle.svg" : "qrc:/tb/info-circle.svg"
        size: Theme.iconS
        color: root.tint
    }

    Text {
        id: label
        anchors { left: icon.right; leftMargin: Theme.spaceS; right: actions.left; rightMargin: Theme.spaceM
                  verticalCenter: parent.verticalCenter }
        text: root.text
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontS
        color: Theme.textPrimary
    }

    Row {
        id: actions
        anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
        spacing: Theme.spaceXs
        UiButton {
            objectName: "bannerAction"
            visible: root.actionText.length > 0
            variant: "secondary"
            text: root.actionText
            onClicked: root.actionClicked()
        }
        UiButton {
            objectName: "bannerClose"
            visible: root.closable
            variant: "ghost"
            iconName: "x"
            toolTip: qsTr("Close")
            onClicked: root.closed()
        }
    }
}
