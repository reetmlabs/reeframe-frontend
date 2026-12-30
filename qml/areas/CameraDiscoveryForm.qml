// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// Finding cameras on the network or typing one in, for the Add cameras
// dialog and first run. All state is the CameraDiscovery model.
Column {
    id: root
    required property CameraDiscovery discovery
    spacing: Theme.spaceM

    Item {
        width: parent.width
        height: Theme.controlHeight
        UiSegmentedControl {
            objectName: "cameraAddMode"
            accessibleName: qsTr("How to add")
            options: [qsTr("Found on network"), qsTr("Add manually")]
            currentIndex: root.discovery.mode
            onActivated: (i) => root.discovery.mode = i
        }
        Row {
            visible: root.discovery.mode === 0
            anchors.right: parent.right
            spacing: Theme.spaceS
            Text {
                objectName: "cameraFoundText"
                anchors.verticalCenter: parent.verticalCenter
                text: root.discovery.foundText
                font.pixelSize: Theme.fontS
                color: Theme.textSecondary
            }
            UiButton {
                objectName: "cameraScan"
                iconName: "refresh"
                text: qsTr("Scan again")
                enabled: !root.discovery.busy
                onClicked: root.discovery.scan()
            }
        }
    }

    // Found on the network.
    Rectangle {
        visible: root.discovery.mode === 0
        width: parent.width
        height: Math.min(Math.max(found.count, 1), 6) * (Theme.rowHeight + Theme.spaceS) + 2
        color: Theme.bgWork
        border.color: Theme.border
        radius: Theme.radiusS
        ListView {
            id: found
            objectName: "cameraFoundList"
            anchors.fill: parent
            anchors.margins: 1
            clip: true
            model: root.discovery
            boundsBehavior: Flickable.StopAtBounds
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Cameras found")
            delegate: AbstractButton {
                id: device
                required property int index
                required property string name
                required property string host
                required property bool ticked
                required property bool tickable
                required property string stateText
                required property string stateTone
                objectName: "foundCamera_" + host
                width: found.width
                height: Theme.rowHeight + Theme.spaceS
                enabled: device.tickable && !root.discovery.busy
                focusPolicy: Qt.TabFocus
                hoverEnabled: true
                Accessible.role: Accessible.CheckBox
                Accessible.name: device.name + ", " + device.host
                Accessible.checked: device.ticked
                Accessible.description: device.stateText
                onClicked: root.discovery.toggle(device.index)
                background: Rectangle {
                    color: device.hovered ? Theme.bgHover : "transparent"
                    border.color: Theme.focus
                    border.width: device.visualFocus ? 2 : 0
                }
                contentItem: Item {
                    TblIcon {
                        id: box
                        anchors { left: parent.left; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                        source: device.ticked ? "qrc:/tb/square-check.svg" : "qrc:/tb/square.svg"
                        size: Theme.iconS + 2
                        color: device.ticked ? Theme.accent : Theme.textTertiary
                        opacity: device.tickable ? 1 : 0.4
                    }
                    Column {
                        anchors { left: box.right; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                        Text {
                            text: device.name
                            font.pixelSize: Theme.fontS
                            color: device.tickable ? Theme.textPrimary : Theme.textTertiary
                        }
                        Text {
                            text: device.host
                            font.pixelSize: Theme.fontXs
                            color: Theme.textTertiary
                        }
                    }
                    Text {
                        anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                        width: Math.min(implicitWidth, parent.width * 0.5)
                        horizontalAlignment: Text.AlignRight
                        elide: Text.ElideRight
                        text: device.stateText
                        font.pixelSize: Theme.fontXs
                        color: device.stateTone === "danger" ? Theme.danger
                             : device.stateTone === "ok" ? Theme.ok : Theme.textTertiary
                    }
                }
            }
        }
    }
    Row {
        visible: root.discovery.mode === 0
        width: parent.width
        spacing: Theme.spaceM
        UiTextField {
            objectName: "cameraAddUsername"
            width: (parent.width - parent.spacing) / 2
            label: qsTr("Username for the ticked cameras")
            text: root.discovery.username
            onEdited: (t) => root.discovery.username = t
        }
        UiTextField {
            objectName: "cameraAddPassword"
            width: (parent.width - parent.spacing) / 2
            label: qsTr("Password")
            secret: true
            text: root.discovery.password
            onEdited: (t) => root.discovery.password = t
        }
    }

    // Added by hand.
    Column {
        visible: root.discovery.mode === 1
        width: parent.width
        spacing: Theme.spaceS
        UiTextField {
            objectName: "cameraManualName"
            width: parent.width
            label: qsTr("Name")
            text: root.discovery.manualName
            onEdited: (t) => root.discovery.manualName = t
        }
        UiTextField {
            objectName: "cameraManualUrl"
            width: parent.width
            label: qsTr("Main stream")
            placeholderText: "rtsp://192.168.1.20:554/main"
            text: root.discovery.manualUrl
            errorText: root.discovery.manualUrlError
            onEdited: (t) => root.discovery.manualUrl = t
        }
        UiTextField {
            objectName: "cameraManualSubUrl"
            width: parent.width
            label: qsTr("Sub stream (optional)")
            text: root.discovery.manualSubUrl
            onEdited: (t) => root.discovery.manualSubUrl = t
        }
        Row {
            width: parent.width
            spacing: Theme.spaceM
            UiTextField {
                objectName: "cameraManualUsername"
                width: (parent.width - parent.spacing) / 2
                label: qsTr("Username")
                text: root.discovery.username
                onEdited: (t) => root.discovery.username = t
            }
            UiTextField {
                objectName: "cameraManualPassword"
                width: (parent.width - parent.spacing) / 2
                label: qsTr("Password")
                secret: true
                text: root.discovery.password
                onEdited: (t) => root.discovery.password = t
            }
        }
    }

    Text {
        objectName: "cameraAddError"
        visible: text.length > 0
        width: parent.width
        text: root.discovery.errorText
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontS
        color: Theme.danger
    }
    Text {
        width: parent.width
        text: qsTr("Location, recording and motion are set after adding, in the camera's settings.")
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontXs
        color: Theme.textTertiary
    }
}
