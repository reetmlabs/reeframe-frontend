// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// Adds another endpoint of the Coordinator this app holds. The app checks
// that it reports the same deployment first; a refusal shows here.
Popup {
    id: root
    objectName: "addEndpointDialog"

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(440, parent ? parent.width - Theme.spaceXl * 2 : 440)
    padding: 0
    closePolicy: Popup.CloseOnEscape
    visible: Connection.endpointDialogOpen

    onOpened: {
        urlField.text = ""
        urlField.forceActiveFocus()
    }
    onClosed: Connection.closeEndpointDialog()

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
            text: qsTr("Add endpoint")
            Accessible.role: Accessible.Heading
            Accessible.name: text
            font.pixelSize: Theme.fontL
            font.weight: Font.Medium
            color: Theme.textPrimary
        }

        Text {
            width: root.width - Theme.spaceXl * 2
            text: qsTr("Another address of Coordinator %1, such as a second node or a replica. It must report the same deployment.").arg(Connection.coordinatorName)
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontXs
            color: Theme.textSecondary
        }

        TextField {
            id: urlField
            width: root.width - Theme.spaceXl * 2
            implicitHeight: Theme.controlHeight + Theme.spaceS
            Accessible.name: qsTr("Endpoint address")
            placeholderText: "https://coordinator-2.example:8443"
            color: Theme.textPrimary
            placeholderTextColor: Theme.textDisabled
            font.pixelSize: Theme.fontS
            leftPadding: Theme.spaceM
            selectionColor: Theme.accent
            onAccepted: Connection.addEndpoint(urlField.text)

            background: Rectangle {
                color: Theme.surface
                border.color: urlField.activeFocus ? Theme.accent : Theme.border
                radius: Theme.radiusS
            }
        }

        ProNotice {
            objectName: "addEndpointNotice"
            width: root.width - Theme.spaceXl * 2
            height: implicitHeight
            radius: Theme.radiusS
            text: Connection.endpointNotice
            pro: false
            onDismissed: Connection.openEndpointDialog()
        }

        Row {
            layoutDirection: Qt.RightToLeft
            spacing: Theme.spaceS
            width: root.width - Theme.spaceXl * 2

            ToolbarButton {
                objectName: "addEndpointConfirm"
                text: Connection.endpointChecking ? qsTr("Checking…") : qsTr("Add")
                Accessible.name: qsTr("Add")
                showText: true
                iconName: "plus"
                enabled: !Connection.endpointChecking
                onClicked: Connection.addEndpoint(urlField.text)
            }
            ToolbarButton {
                text: qsTr("Cancel")
                showText: true
                iconSize: 0
                onClicked: Connection.closeEndpointDialog()
            }
        }
    }
}
