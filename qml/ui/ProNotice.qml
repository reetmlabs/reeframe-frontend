// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// A server's refusal, shown where the user clicked: its message as sent,
// with Learn more for a Pro feature when the server sent a link, and a
// close button. Calm on purpose:
// info colour, never an error.
Rectangle {
    id: root

    property string text: ""
    property bool pro: false
    // The server sent a Learn more link with the refusal.
    property bool canLearnMore: false

    signal learnMore()
    signal dismissed()

    visible: text.length > 0
    implicitHeight: visible ? Math.max(Theme.controlHeight + Theme.spaceS, label.implicitHeight + Theme.spaceS * 2) : 0
    color: root.pro ? Theme.bgSelected : Theme.warningSoft

    Accessible.role: Accessible.AlertMessage
    Accessible.name: root.text

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.border
    }

    TblIcon {
        id: icon
        anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
        source: root.pro ? "qrc:/tb/info-circle.svg" : "qrc:/tb/lock.svg"
        size: Theme.iconS
        color: root.pro ? Theme.accent : Theme.warning
    }

    Text {
        id: label
        anchors { left: icon.right; leftMargin: Theme.spaceS; right: actions.left; rightMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
        text: root.text
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontS
        color: Theme.textPrimary
    }

    Row {
        id: actions
        anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
        spacing: Theme.spaceXs

        ToolbarButton {
            objectName: "proNoticeLearnMore"
            visible: root.pro && root.canLearnMore
            text: qsTr("Learn more")
            showText: true
            iconName: "external-link"
            onClicked: root.learnMore()
        }
        ToolbarButton {
            objectName: "proNoticeClose"
            text: qsTr("Close")
            iconName: "x"
            onClicked: root.dismissed()
        }
    }
}
