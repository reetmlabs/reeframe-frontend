// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// Asks before signing the user out of the Coordinator on every device. The
// text and the outcome come from the Connection view model.
Popup {
    id: root
    objectName: "signOutAllDevicesDialog"

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(460, parent ? parent.width - Theme.spaceXl * 2 : 460)
    padding: 0
    closePolicy: Popup.CloseOnEscape
    visible: Connection.signOutAllOpen
    onClosed: Connection.cancelSignOutAllDevices()

    background: Rectangle {
        color: Theme.surfaceCard
        border.color: Theme.border
        radius: Theme.radiusM
    }

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.5)
    }

    contentItem: Column {
        padding: Theme.spaceXl
        spacing: Theme.spaceM

        Text {
            width: root.width - Theme.spaceXl * 2
            text: qsTr("Sign out on all devices?")
            Accessible.role: Accessible.Heading
            Accessible.name: text
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontL
            font.weight: Font.Medium
            color: Theme.textPrimary
        }

        Text {
            objectName: "signOutAllDevicesText"
            width: root.width - Theme.spaceXl * 2
            text: Connection.signOutAllText
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
        }

        Text {
            objectName: "signOutAllDevicesNotice"
            visible: text.length > 0
            width: root.width - Theme.spaceXl * 2
            text: Connection.signOutAllNotice
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontS
            color: Theme.danger
        }

        Row {
            layoutDirection: Qt.RightToLeft
            spacing: Theme.spaceS
            width: root.width - Theme.spaceXl * 2

            ToolbarButton {
                objectName: "signOutAllDevicesConfirm"
                text: Connection.signOutAllBusy ? qsTr("Signing out…") : qsTr("Sign out everywhere")
                showText: true
                iconName: "logout"
                enabled: !Connection.signOutAllBusy
                onClicked: Connection.confirmSignOutAllDevices()
            }
            ToolbarButton {
                objectName: "signOutAllDevicesCancel"
                text: qsTr("Cancel")
                showText: true
                iconSize: 0
                onClicked: Connection.cancelSignOutAllDevices()
            }
        }
    }
}
