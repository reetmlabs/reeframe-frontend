// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// The Cameras dialogs, opened and closed by Cameras' state.
Item {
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
