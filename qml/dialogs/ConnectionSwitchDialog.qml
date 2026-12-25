// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// Asks before the app switches how it reaches its sites, and says what goes
// from this app. The text comes from the Connection view model.
Popup {
    id: root
    objectName: "connectionSwitchDialog"

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(460, parent ? parent.width - Theme.spaceXl * 2 : 460)
    padding: 0
    closePolicy: Popup.CloseOnEscape
    visible: Connection.confirmOpen
    onClosed: Connection.cancelSwitch()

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
            text: Connection.confirmTitle
            Accessible.role: Accessible.Heading
            Accessible.name: text
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontL
            font.weight: Font.Medium
            color: Theme.textPrimary
        }

        Text {
            objectName: "connectionSwitchText"
            width: root.width - Theme.spaceXl * 2
            text: Connection.confirmText
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
        }

        Row {
            layoutDirection: Qt.RightToLeft
            spacing: Theme.spaceS
            width: root.width - Theme.spaceXl * 2

            ToolbarButton {
                objectName: "connectionSwitchConfirm"
                text: qsTr("Remove and switch")
                showText: true
                iconName: "trash"
                onClicked: {
                    Connection.confirmSwitch()
                    Shell.setSection("sites", Connection.pendingSection)
                }
            }
            ToolbarButton {
                objectName: "connectionSwitchCancel"
                text: qsTr("Cancel")
                showText: true
                iconSize: 0
                onClicked: Connection.cancelSwitch()
            }
        }
    }
}
