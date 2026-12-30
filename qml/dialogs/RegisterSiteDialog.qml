// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// Coordinator mode: registers a new site on the Coordinator. A refusal, such
// as the Community site limit, shows here above the buttons, as the
// Coordinator sent it.
Popup {
    id: root
    objectName: "registerSiteDialog"

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(440, parent ? parent.width - Theme.spaceXl * 2 : 440)
    padding: 0
    closePolicy: Popup.CloseOnEscape
    visible: Sites.registerOpen

    onOpened: {
        nameField.text = ""
        urlField.text = ""
        nameField.forceActiveFocus()
    }
    onClosed: Sites.closeRegistration()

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

        Row {
            spacing: Theme.spaceS
            TblIcon { source: "qrc:/tb/world.svg"; size: Theme.iconM; color: Theme.textPrimary; anchors.verticalCenter: parent.verticalCenter }
            Text {
                text: qsTr("Add site")
                Accessible.role: Accessible.Heading
                Accessible.name: text
                font.pixelSize: Theme.fontL
                font.weight: Font.Medium
                color: Theme.textPrimary
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        Text {
            width: root.width - Theme.spaceXl * 2
            text: qsTr("The site is registered on %1.").arg(Sites.coordinatorUrl)
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontXs
            color: Theme.textSecondary
        }

        Text {
            text: qsTr("Display name")
            font.pixelSize: Theme.fontXs
            color: Theme.textSecondary
        }

        TextField {
            id: nameField
            width: root.width - Theme.spaceXl * 2
            implicitHeight: Theme.controlHeight + Theme.spaceS
            Accessible.name: qsTr("Display name")
            placeholderText: qsTr("e.g. Warehouse")
            color: Theme.textPrimary
            placeholderTextColor: Theme.textDisabled
            font.pixelSize: Theme.fontS
            leftPadding: Theme.spaceM
            selectionColor: Theme.accent
            onTextEdited: Sites.dismissRegisterNotice()

            background: Rectangle {
                color: Theme.surface
                border.color: nameField.activeFocus ? Theme.accent : Theme.border
                radius: Theme.radiusS
            }
        }

        Text {
            text: qsTr("Address")
            font.pixelSize: Theme.fontXs
            color: Theme.textSecondary
        }

        TextField {
            id: urlField
            width: root.width - Theme.spaceXl * 2
            implicitHeight: Theme.controlHeight + Theme.spaceS
            Accessible.name: qsTr("Address")
            placeholderText: "https://192.168.1.100:8080"
            color: Theme.textPrimary
            placeholderTextColor: Theme.textDisabled
            font.pixelSize: Theme.fontS
            leftPadding: Theme.spaceM
            selectionColor: Theme.accent
            onTextEdited: Sites.dismissRegisterNotice()
            onAccepted: Sites.registerSite(nameField.text, urlField.text)

            background: Rectangle {
                color: Theme.surface
                border.color: urlField.activeFocus ? Theme.accent : Theme.border
                radius: Theme.radiusS
            }
        }

        // The Coordinator's refusal, where the user clicked Register.
        ProNotice {
            objectName: "registerSiteNotice"
            width: root.width - Theme.spaceXl * 2
            height: implicitHeight
            radius: Theme.radiusS
            text: Sites.registerNoticeText
            pro: Sites.registerNoticePro
            canLearnMore: Sites.canLearnMore
            onLearnMore: Sites.learnMore()
            onDismissed: Sites.dismissRegisterNotice()
        }

        Row {
            layoutDirection: Qt.RightToLeft
            spacing: Theme.spaceS
            width: root.width - Theme.spaceXl * 2

            ToolbarButton {
                objectName: "registerSiteConfirm"
                text: Sites.registering ? qsTr("Registering…") : qsTr("Register")
                Accessible.name: qsTr("Register")
                showText: true
                iconName: "plus"
                enabled: !Sites.registering
                onClicked: Sites.registerSite(nameField.text, urlField.text)
            }
            ToolbarButton {
                objectName: "registerSiteCancel"
                text: qsTr("Cancel")
                showText: true
                iconSize: 0
                onClicked: Sites.closeRegistration()
            }
        }
    }
}
