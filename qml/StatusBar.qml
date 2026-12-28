// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// The bar along the bottom: only things worth knowing at a glance, each one
// opening the place where it can be dealt with. The texts and states come
// from StatusInfo.
Rectangle {
    id: root

    implicitHeight: Theme.statusBarHeight
    color: Theme.bgApp

    Accessible.role: Accessible.StatusBar
    Accessible.name: qsTr("Status")

    Rectangle {
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 1
        color: Theme.border
    }

    component Item_: AbstractButton {
        id: item
        property string iconName: ""
        property string state_: ""
        property string commandId: ""

        readonly property color tone: state_ === "danger" ? Theme.danger
                                    : state_ === "warning" ? Theme.warning
                                    : Theme.textSecondary

        height: root.height
        implicitWidth: row.implicitWidth + Theme.spaceS * 2
        hoverEnabled: commandId.length > 0
        enabled: true
        focusPolicy: commandId.length > 0 ? Qt.TabFocus : Qt.NoFocus
        Accessible.role: commandId.length > 0 ? Accessible.Button : Accessible.StaticText
        Accessible.name: text

        onClicked: if (commandId.length > 0) CommandRegistry.trigger(commandId)

        background: Rectangle {
            color: item.state_ === "danger" ? Theme.dangerSoft
                 : item.state_ === "warning" ? Theme.warningSoft
                 : item.hovered ? Theme.bgHover : "transparent"
            border.width: item.visualFocus ? 2 : 0
            border.color: Theme.focus
        }

        contentItem: Item {
            Row {
                id: row
                anchors.centerIn: parent
                spacing: Theme.spaceXs + 2
                TblIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    source: item.iconName.length > 0 ? "qrc:/tb/" + item.iconName + ".svg" : ""
                    size: Theme.iconS - 3
                    color: item.state_ === "ok" ? Theme.ok : item.tone
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: item.text
                    font.pixelSize: Theme.fontS
                    font.features: { "tnum": 1 }
                    color: item.tone
                }
            }
        }
    }

    Row {
        anchors { left: parent.left; leftMargin: Theme.spaceXs; top: parent.top; bottom: parent.bottom; topMargin: 1 }

        Item_ {
            objectName: "statusSite"
            iconName: StatusInfo.siteIcon
            text: StatusInfo.siteText
            state_: StatusInfo.siteState === "ok" ? "" : StatusInfo.siteState
            commandId: StatusInfo.siteCommand
        }
        Item_ {
            objectName: "statusRecording"
            iconName: "player-record"
            text: StatusInfo.recordingText
            state_: StatusInfo.recordingState === "ok" ? "" : StatusInfo.recordingState
            commandId: "area.cameras"
        }
        Item_ {
            objectName: "statusDisk"
            visible: StatusInfo.diskText.length > 0
            iconName: "database"
            text: StatusInfo.diskText
            state_: StatusInfo.diskState === "ok" ? "" : StatusInfo.diskState
            commandId: "area.health"
        }
        Item_ {
            objectName: "statusStreams"
            iconName: "video"
            text: StatusInfo.streamsText
        }
        Item_ {
            objectName: "statusAlerts"
            visible: Alerts.count > 0
            iconName: "bell"
            text: Alerts.text
            state_: "danger"
            commandId: "alerts.open"
        }
        Item_ {
            objectName: "statusExport"
            visible: StatusInfo.exportRunning
            iconName: "download"
            text: StatusInfo.exportText
            commandId: StatusInfo.exportCommand
            JobsPopup {
                objectName: "jobsPopup"
                x: 0
                y: -height - Theme.spaceXs
            }
        }
    }

    Row {
        anchors { right: parent.right; rightMargin: Theme.spaceXs; top: parent.top; bottom: parent.bottom; topMargin: 1 }

        Item_ {
            objectName: "statusClock"
            iconName: "clock"
            text: StatusInfo.clockText
        }
    }
}
