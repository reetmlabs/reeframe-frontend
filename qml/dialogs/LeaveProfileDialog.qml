// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// Switching profiles or quitting while the profile is unsaved: Save, Don't
// save or Cancel.
UiDialog {
    id: root

    objectName: "leaveProfileDialog"
    title: qsTr("Unsaved changes")
    iconName: "device-floppy"
    visible: Matrices.leaveAsked
    onClosed: if (Matrices.leaveAsked) Matrices.answerLeave("cancel")

    Text {
        width: parent.width
        text: Matrices.leaveQuestion
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontS
        color: Theme.textPrimary
    }
    buttons: [
        UiButton { text: qsTr("Cancel"); onClicked: Matrices.answerLeave("cancel") },
        UiButton {
            objectName: "leaveDiscard"
            text: qsTr("Don't save")
            onClicked: Matrices.answerLeave("discard")
        },
        UiButton {
            objectName: "leaveSave"
            variant: "primary"
            iconName: "device-floppy"
            text: qsTr("Save")
            onClicked: Matrices.answerLeave("save")
        }
    ]
}
