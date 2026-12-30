// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// Asks before Remove matrix takes a matrix with cameras out of the profile.
UiDialog {
    id: root

    property MatrixEntry matrix

    objectName: "removeMatrixDialog"
    title: qsTr("Remove matrix")
    iconName: "trash"
    onClosed: if (root.matrix && root.matrix.removeAsked) root.matrix.answerRemove(false)

    Text {
        width: parent.width
        text: root.matrix ? root.matrix.removeQuestion : ""
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontS
        color: Theme.textPrimary
    }
    buttons: [
        UiButton { text: qsTr("Cancel"); onClicked: root.matrix.answerRemove(false) },
        UiButton {
            objectName: "removeMatrixConfirm"
            variant: "danger"
            iconName: "trash"
            text: qsTr("Remove")
            onClicked: root.matrix.answerRemove(true)
        }
    ]
}
