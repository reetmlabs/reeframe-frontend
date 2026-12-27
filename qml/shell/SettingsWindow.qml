// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// All settings in one window over the app (Ctrl+,). Sections on the left,
// the section's rows on the right; "Find a setting" lists matching rows from
// every section. Changes apply at once. Rows and values are Preferences (C++).
Popup {
    id: root

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - Theme.spaceXl * 2 : 880, Math.round(880 * Theme.scale))
    height: Math.min(parent ? parent.height - Theme.spaceXl * 2 : 620, Math.round(620 * Theme.scale))
    modal: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    visible: Preferences.open

    onOpened: { Shell.modalOpen = true; findField.field.forceActiveFocus() }
    onClosed: { Shell.modalOpen = false; Preferences.open = false }

    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.5) }

    background: Rectangle {
        color: Theme.bgRaised
        border.color: Theme.border
        radius: Theme.radiusM
    }

    contentItem: Item {
        objectName: "settingsView"
        Accessible.role: Accessible.Dialog
        Accessible.name: qsTr("Settings")

        // Sections
        Rectangle {
            id: sectionPane
            width: Math.round(220 * Theme.scale)
            height: parent.height
            color: Theme.bgPanel
            radius: Theme.radiusM

            Column {
                anchors { fill: parent; margins: Theme.spaceS }
                spacing: 2
                UiTextField {
                    id: findField
                    objectName: "settingsFind"
                    width: parent.width
                    placeholderText: qsTr("Find a setting")
                    accessibleName: qsTr("Find a setting")
                    text: Preferences.query
                    onEdited: (text) => Preferences.query = text
                }
                Item { width: 1; height: Theme.spaceS }
                Repeater {
                    model: Preferences.sections
                    UiButton {
                        required property var modelData
                        objectName: "settingsSection_" + modelData.id
                        width: parent.width
                        variant: "ghost"
                        leftAligned: true
                        iconName: modelData.icon
                        text: modelData.title
                        toggle: true
                        checked: Preferences.query.length === 0 && Preferences.current === modelData.id
                        opacity: modelData.matches ? 1 : 0.4
                        onClicked: Preferences.current = modelData.id
                    }
                }
            }
            Text {
                anchors { left: parent.left; bottom: parent.bottom; margins: Theme.spaceM }
                text: qsTr("Changes apply at once.")
                font.pixelSize: Theme.fontXs
                color: Theme.textTertiary
            }
        }

        // Rows
        Item {
            anchors { left: sectionPane.right; right: parent.right; top: parent.top; bottom: parent.bottom
                      leftMargin: Theme.spaceL; rightMargin: Theme.spaceL; topMargin: Theme.spaceL }

            Column {
                id: header
                width: parent.width - closeButton.width
                spacing: 2
                Text {
                    objectName: "settingsHeading"
                    text: Preferences.heading
                    font.pixelSize: Theme.fontL
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                Text {
                    visible: text.length > 0
                    text: Preferences.subheading
                    font.pixelSize: Theme.fontXs
                    color: Theme.textSecondary
                }
            }
            UiButton {
                id: closeButton
                anchors.right: parent.right
                variant: "ghost"
                iconName: "x"
                toolTip: qsTr("Close  Esc")
                Accessible.name: qsTr("Close settings")
                onClicked: Preferences.open = false
            }

            Flickable {
                id: rowsArea
                anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom
                          topMargin: Theme.spaceM }
                contentHeight: rowsFlow.height + Theme.spaceL
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                Flow {
                    id: rowsFlow
                    width: rowsArea.width - Theme.spaceS
                    spacing: Theme.spaceS
                    Accessible.role: Accessible.List
                    Accessible.name: Preferences.heading
                    Repeater {
                        model: Preferences
                        delegate: SettingsRow {
                            flowWidth: rowsFlow.width
                        }
                    }
                }
            }
        }
    }

    UiDialog {
        id: passwordDialog
        objectName: "passwordDialog"
        title: qsTr("Change password")
        iconName: "key"
        visible: Preferences.passwordOpen
        onClosed: Preferences.passwordOpen = false
        onOpened: { currentPassword.text = ""; newPassword.text = ""; againPassword.text = "" }
        Column {
            width: parent.width
            spacing: Theme.spaceS
            UiTextField { id: currentPassword; objectName: "currentPassword"; width: parent.width; label: qsTr("Current password"); secret: true }
            UiTextField { id: newPassword; objectName: "newPassword"; width: parent.width; label: qsTr("New password"); secret: true; placeholderText: qsTr("At least 8 characters") }
            UiTextField {
                id: againPassword
                objectName: "againPassword"
                width: parent.width
                label: qsTr("New password again")
                secret: true
                errorText: Preferences.passwordError
                onAccepted: Preferences.changePassword(currentPassword.text, newPassword.text, againPassword.text)
            }
        }
        buttons: [
            UiButton { text: qsTr("Cancel"); onClicked: Preferences.passwordOpen = false },
            UiButton {
                objectName: "passwordSave"
                variant: "primary"
                text: qsTr("Change password")
                enabled: !Preferences.passwordBusy
                onClicked: Preferences.changePassword(currentPassword.text, newPassword.text, againPassword.text)
            }
        ]
    }
}
