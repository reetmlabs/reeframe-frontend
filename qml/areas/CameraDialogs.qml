// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// The Cameras dialogs, opened and closed by Cameras' state.
Item {
    CameraDiscovery {
        id: finder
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
        onOpened: finder.start()
        onClosed: Cameras.addDialogOpen = false

        CameraDiscoveryForm {
            width: parent.width
            discovery: finder
        }

        buttons: [
            UiButton { text: qsTr("Cancel"); onClicked: Cameras.addDialogOpen = false },
            UiButton {
                objectName: "cameraAddConfirm"
                variant: "primary"
                iconName: "plus"
                text: finder.addText
                enabled: finder.canAdd
                onClicked: finder.add()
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
