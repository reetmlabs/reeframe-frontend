// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// A labelled text field. With secret, it hides what is typed and has an
// eye button to show it.
Column {
    id: root

    property string label: ""
    property alias text: field.text
    property alias placeholderText: field.placeholderText
    property alias readOnly: field.readOnly
    property alias validator: field.validator
    property alias inputMethodHints: field.inputMethodHints
    property bool secret: false
    // Shown under the field in the error colour, e.g. "Enter an RTSP URL".
    property string errorText: ""
    property string accessibleName: root.label
    readonly property alias field: field

    signal edited(string text)
    signal accepted()

    spacing: Theme.spaceXs
    width: Math.round(240 * Theme.scale)

    Text {
        visible: root.label.length > 0
        text: root.label
        font.pixelSize: Theme.fontS
        color: Theme.textSecondary
    }

    TextField {
        id: field
        property bool revealed: false
        width: parent.width
        height: Theme.controlHeight + 4
        rightPadding: root.secret ? eye.width + Theme.spaceS : Theme.spaceS
        echoMode: root.secret && !revealed ? TextInput.Password : TextInput.Normal
        color: Theme.textPrimary
        placeholderTextColor: Theme.textTertiary
        selectionColor: Theme.accent
        font.pixelSize: Theme.fontS
        Accessible.name: root.accessibleName
        Accessible.description: root.errorText
        onTextEdited: root.edited(text)
        onAccepted: root.accepted()
        background: Rectangle {
            color: field.readOnly ? Theme.bgPanel : Theme.bgWork
            radius: Theme.radiusS
            border.color: root.errorText.length > 0 ? Theme.danger : field.activeFocus ? Theme.focus : Theme.border
            border.width: field.activeFocus ? 2 : 1
        }
        AbstractButton {
            id: eye
            objectName: "revealButton"
            visible: root.secret
            anchors { right: parent.right; rightMargin: Theme.spaceXs; verticalCenter: parent.verticalCenter }
            width: Theme.iconM
            height: Theme.iconM
            focusPolicy: Qt.NoFocus
            Accessible.role: Accessible.Button
            Accessible.name: field.revealed ? qsTr("Hide password") : qsTr("Show password")
            onClicked: field.revealed = !field.revealed
            TblIcon {
                anchors.centerIn: parent
                source: field.revealed ? "qrc:/tb/eye-off.svg" : "qrc:/tb/eye.svg"
                size: Theme.iconS
                color: Theme.textSecondary
            }
        }
    }

    Text {
        visible: root.errorText.length > 0
        width: parent.width
        text: root.errorText
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontXs
        color: Theme.danger
    }
}
