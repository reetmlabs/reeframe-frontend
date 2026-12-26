// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// The Live profile dialogs: a name for a new profile, a rename or Save as;
// the delete confirmation; and the site to share a profile with. Each one
// opens and closes with LiveLayout's state.
Item {
    id: root

    component DialogFrame: Popup {
        modal: true
        anchors.centerIn: Overlay.overlay
        padding: Theme.spaceXl
        closePolicy: Popup.CloseOnEscape
        background: Rectangle {
            color: Theme.bgRaised
            border.color: Theme.border
            radius: Theme.radiusM
        }
        Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.5) }
    }

    DialogFrame {
        id: nameDialog
        objectName: "profileNameDialog"
        visible: LiveLayout.nameDialog.length > 0
        onOpened: {
            nameField.text = LiveLayout.nameDialogInitial
            nameField.selectAll()
            nameField.forceActiveFocus()
        }
        onClosed: LiveLayout.closeNameDialog()

        contentItem: Column {
            width: Math.round(340 * Theme.scale)
            spacing: Theme.spaceM
            Accessible.role: Accessible.Dialog
            Accessible.name: LiveLayout.nameDialogTitle

            Text {
                text: LiveLayout.nameDialogTitle
                color: Theme.textPrimary
                font.pixelSize: Theme.fontL
                font.weight: Font.DemiBold
            }
            TextField {
                id: nameField
                objectName: "profileNameField"
                width: parent.width
                height: Theme.controlHeight + 4
                placeholderText: qsTr("Name, e.g. Entrances")
                color: Theme.textPrimary
                placeholderTextColor: Theme.textTertiary
                selectionColor: Theme.accent
                font.pixelSize: Theme.fontS
                Accessible.name: qsTr("Name")
                onAccepted: LiveLayout.submitName(text)
                background: Rectangle {
                    color: Theme.bgWork
                    radius: Theme.radiusS
                    border.color: nameField.activeFocus ? Theme.focus : Theme.border
                    border.width: nameField.activeFocus ? 2 : 1
                }
            }
            Row {
                anchors.right: parent.right
                spacing: Theme.spaceS
                UiButton {
                    text: qsTr("Cancel")
                    onClicked: LiveLayout.closeNameDialog()
                }
                UiButton {
                    objectName: "profileNameSubmit"
                    variant: "primary"
                    text: LiveLayout.nameDialogAction
                    enabled: nameField.text.trim().length > 0
                    onClicked: LiveLayout.submitName(nameField.text)
                }
            }
        }
    }

    ConfirmDialog {
        objectName: "profileDeleteDialog"
        visible: LiveLayout.deleteProfileId.length > 0
        title: qsTr("Delete profile")
        message: LiveLayout.deleteMessage
        confirmLabel: qsTr("Delete")
        onConfirmed: LiveLayout.confirmDelete()
        onClosed: LiveLayout.closeDelete()
    }

    DialogFrame {
        objectName: "profileSharePicker"
        visible: LiveLayout.shareProfileId.length > 0
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: LiveLayout.closeShare()

        contentItem: Column {
            id: shareColumn
            width: Math.round(300 * Theme.scale)
            spacing: Theme.spaceS
            Accessible.role: Accessible.Dialog
            Accessible.name: qsTr("Share with site")

            Text {
                text: qsTr("Share with site")
                color: Theme.textPrimary
                font.pixelSize: Theme.fontL
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("The profile shows in that site's Profiles list too.")
                color: Theme.textSecondary
                font.pixelSize: Theme.fontS
                bottomPadding: Theme.spaceXs
            }
            Repeater {
                model: SiteManager
                UiButton {
                    required property string siteId
                    required property string siteName
                    width: shareColumn.width
                    variant: "ghost"
                    leftAligned: true
                    iconName: "building"
                    text: siteName
                    onClicked: LiveLayout.shareWith(siteId)
                }
            }
        }
    }
}
