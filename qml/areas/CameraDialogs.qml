// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// The Cameras dialogs, opened and closed by Cameras' state.
Item {
    CameraDiscovery {
        id: discovery
        onFinished: (message) => {
            Toasts.show(message)
            Cameras.addDialogOpen = false
        }
    }

    UiDialog {
        id: addDialog
        objectName: "cameraAddDialog"
        title: qsTr("Add cameras")
        iconName: "video-plus"
        dialogWidth: Math.round(600 * Theme.scale)
        visible: Cameras.addDialogOpen
        onOpened: discovery.start()
        onClosed: Cameras.addDialogOpen = false

        Column {
            width: parent.width
            spacing: Theme.spaceM

            Item {
                width: parent.width
                height: Theme.controlHeight
                UiSegmentedControl {
                    objectName: "cameraAddMode"
                    accessibleName: qsTr("How to add")
                    options: [qsTr("Found on network"), qsTr("Add manually")]
                    currentIndex: discovery.mode
                    onActivated: (i) => discovery.mode = i
                }
                Row {
                    visible: discovery.mode === 0
                    anchors.right: parent.right
                    spacing: Theme.spaceS
                    Text {
                        objectName: "cameraFoundText"
                        anchors.verticalCenter: parent.verticalCenter
                        text: discovery.foundText
                        font.pixelSize: Theme.fontS
                        color: Theme.textSecondary
                    }
                    UiButton {
                        objectName: "cameraScan"
                        iconName: "refresh"
                        text: qsTr("Scan again")
                        enabled: !discovery.busy
                        onClicked: discovery.scan()
                    }
                }
            }

            // Found on the network.
            Rectangle {
                visible: discovery.mode === 0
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
                    model: discovery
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
                        enabled: device.tickable && !discovery.busy
                        focusPolicy: Qt.TabFocus
                        hoverEnabled: true
                        Accessible.role: Accessible.CheckBox
                        Accessible.name: device.name + ", " + device.host
                        Accessible.checked: device.ticked
                        Accessible.description: device.stateText
                        onClicked: discovery.toggle(device.index)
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
                visible: discovery.mode === 0
                width: parent.width
                spacing: Theme.spaceM
                UiTextField {
                    objectName: "cameraAddUsername"
                    width: (parent.width - parent.spacing) / 2
                    label: qsTr("Username for the ticked cameras")
                    text: discovery.username
                    onEdited: (t) => discovery.username = t
                }
                UiTextField {
                    objectName: "cameraAddPassword"
                    width: (parent.width - parent.spacing) / 2
                    label: qsTr("Password")
                    secret: true
                    text: discovery.password
                    onEdited: (t) => discovery.password = t
                }
            }

            // Added by hand.
            Column {
                visible: discovery.mode === 1
                width: parent.width
                spacing: Theme.spaceS
                UiTextField {
                    objectName: "cameraManualName"
                    width: parent.width
                    label: qsTr("Name")
                    text: discovery.manualName
                    onEdited: (t) => discovery.manualName = t
                }
                UiTextField {
                    objectName: "cameraManualUrl"
                    width: parent.width
                    label: qsTr("Main stream")
                    placeholderText: "rtsp://192.168.1.20:554/main"
                    text: discovery.manualUrl
                    errorText: discovery.manualUrlError
                    onEdited: (t) => discovery.manualUrl = t
                }
                UiTextField {
                    objectName: "cameraManualSubUrl"
                    width: parent.width
                    label: qsTr("Sub stream (optional)")
                    text: discovery.manualSubUrl
                    onEdited: (t) => discovery.manualSubUrl = t
                }
                Row {
                    width: parent.width
                    spacing: Theme.spaceM
                    UiTextField {
                        objectName: "cameraManualUsername"
                        width: (parent.width - parent.spacing) / 2
                        label: qsTr("Username")
                        text: discovery.username
                        onEdited: (t) => discovery.username = t
                    }
                    UiTextField {
                        objectName: "cameraManualPassword"
                        width: (parent.width - parent.spacing) / 2
                        label: qsTr("Password")
                        secret: true
                        text: discovery.password
                        onEdited: (t) => discovery.password = t
                    }
                }
            }

            Text {
                objectName: "cameraAddError"
                visible: text.length > 0
                width: parent.width
                text: discovery.errorText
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

        buttons: [
            UiButton { text: qsTr("Cancel"); onClicked: Cameras.addDialogOpen = false },
            UiButton {
                objectName: "cameraAddConfirm"
                variant: "primary"
                iconName: "plus"
                text: discovery.addText
                enabled: discovery.canAdd
                onClicked: discovery.add()
            }
        ]
    }

    UiDialog {
        objectName: "cameraDeleteDialog"
        title: qsTr("Delete cameras")
        iconName: "trash"
        visible: Cameras.deleteDialogOpen
        onClosed: Cameras.deleteDialogOpen = false
        Text {
            width: parent.width
            text: Cameras.deleteQuestion
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontS
            color: Theme.textPrimary
        }
        buttons: [
            UiButton { text: qsTr("Cancel"); onClicked: Cameras.deleteDialogOpen = false },
            UiButton {
                objectName: "cameraDeleteConfirm"
                variant: "danger"
                text: qsTr("Delete")
                onClicked: Cameras.confirmDelete()
            }
        ]
    }
}
