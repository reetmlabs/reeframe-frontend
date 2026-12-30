// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// First run: Connect, Account, Cameras, Done, with a step indicator on top
// and Skip on every step. The steps and every rule are FirstRun (C++).
Rectangle {
    id: root
    color: Theme.bgWork

    component Card: AbstractButton {
        id: card
        property string iconName: ""
        property string title: ""
        property string detail: ""
        default property alias content: cardBody.data
        width: Math.round(400 * Theme.scale)
        height: cardColumn.implicitHeight + Theme.spaceL * 2
        focusPolicy: Qt.TabFocus
        Accessible.role: Accessible.RadioButton
        Accessible.name: card.title
        Accessible.checked: card.checked
        background: Rectangle {
            radius: Theme.radiusM
            color: Theme.bgPanel
            border.width: card.checked || card.visualFocus ? 2 : 1
            border.color: card.visualFocus ? Theme.focus : card.checked ? Theme.accent : Theme.border
        }
        contentItem: Column {
            id: cardColumn
            x: Theme.spaceL
            y: Theme.spaceL
            width: card.width - Theme.spaceL * 2
            spacing: Theme.spaceS
            Row {
                spacing: Theme.spaceS
                TblIcon { source: "qrc:/tb/" + card.iconName + ".svg"; size: Theme.iconM; color: Theme.textPrimary; anchors.verticalCenter: parent.verticalCenter }
                Text { text: card.title; font.pixelSize: Theme.fontM; font.weight: Font.DemiBold; color: Theme.textPrimary }
            }
            Text { width: parent.width; text: card.detail; wrapMode: Text.Wrap; font.pixelSize: Theme.fontXs; color: Theme.textSecondary }
            Column { id: cardBody; width: parent.width; spacing: Theme.spaceS }
        }
    }

    Flickable {
        anchors.fill: parent
        contentHeight: page.height + Theme.space3xl
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: page
            width: Math.min(parent.width - Theme.spaceXl * 2, Math.round(840 * Theme.scale))
            x: (parent.width - width) / 2
            y: Theme.space3xl
            spacing: Theme.spaceL

            Item {
                width: parent.width
                height: firstRunLogo.height + Theme.spaceL
                BrandLogo { id: firstRunLogo; objectName: "firstRunLogo"; anchors.horizontalCenter: parent.horizontalCenter }
            }

            // Step indicator
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.spaceS
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Setup steps")
                Repeater {
                    model: FirstRun.steps
                    Row {
                        id: stepItem
                        required property int index
                        required property string modelData
                        spacing: Theme.spaceS
                        Accessible.role: Accessible.ListItem
                        Accessible.name: qsTr("Step %1, %2").arg(index + 1).arg(modelData)
                        Accessible.selected: FirstRun.step === index
                        Rectangle {
                            width: Theme.iconM + 4
                            height: width
                            radius: width / 2
                            anchors.verticalCenter: parent.verticalCenter
                            color: FirstRun.step >= stepItem.index ? Theme.accentFill : Theme.bgHover
                            Text {
                                anchors.centerIn: parent
                                visible: FirstRun.step <= stepItem.index
                                text: stepItem.index + 1
                                font.pixelSize: Theme.fontXs
                                color: FirstRun.step >= stepItem.index ? Theme.textOnAccent : Theme.textSecondary
                            }
                            TblIcon {
                                anchors.centerIn: parent
                                visible: FirstRun.step > stepItem.index
                                source: "qrc:/tb/check.svg"
                                size: Theme.iconS
                                color: Theme.textOnAccent
                            }
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: stepItem.modelData
                            font.pixelSize: Theme.fontS
                            color: FirstRun.step === stepItem.index ? Theme.textPrimary : Theme.textSecondary
                        }
                        Rectangle {
                            visible: stepItem.index < 3
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.round(48 * Theme.scale)
                            height: 1
                            color: Theme.border
                        }
                    }
                }
            }

            Column {
                width: parent.width
                spacing: Theme.spaceXs
                Text {
                    objectName: "firstRunTitle"
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: [qsTr("Connect to your Reeframe server"), qsTr("Sign in to %1").arg(FirstRun.siteName),
                           qsTr("Add your cameras"), qsTr("Ready")][FirstRun.step]
                    font.pixelSize: Theme.fontXl
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(implicitWidth, parent.width)
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: [qsTr("Where are your cameras recorded?"),
                           qsTr("On a new server this creates its admin account with the name and password you choose."),
                           FirstRun.discovery.foundText,
                           FirstRun.doneText][FirstRun.step]
                    font.pixelSize: Theme.fontS
                    color: Theme.textSecondary
                }
            }

            // 1. Connect
            Row {
                visible: FirstRun.step === 0
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.spaceM
                Card {
                    objectName: "firstRunServer"
                    iconName: "server"
                    title: qsTr("A server on my network")
                    detail: qsTr("This computer or another one on the same network.")
                    checked: FirstRun.connectMode === "server"
                    onClicked: FirstRun.connectMode = "server"
                    UiTextField {
                        objectName: "firstRunServerUrl"
                        width: parent.width
                        label: qsTr("Server address")
                        placeholderText: "https://192.168.1.10:8080"
                        text: FirstRun.serverUrl
                        onEdited: (t) => { FirstRun.connectMode = "server"; FirstRun.serverUrl = t }
                        onAccepted: FirstRun.next()
                    }
                    Row {
                        spacing: Theme.spaceS
                        UiButton {
                            objectName: "firstRunTest"
                            iconName: "plug"
                            text: qsTr("Test")
                            enabled: FirstRun.serverUrl.length > 0 && !FirstRun.busy
                            onClicked: FirstRun.test()
                        }
                        Text {
                            objectName: "firstRunTestResult"
                            anchors.verticalCenter: parent.verticalCenter
                            text: FirstRun.testText
                            font.pixelSize: Theme.fontXs
                            color: FirstRun.testTone === "ok" ? Theme.ok : FirstRun.testTone === "danger" ? Theme.danger
                                 : FirstRun.testTone === "warning" ? Theme.warning : Theme.textSecondary
                            Accessible.role: Accessible.StaticText
                            Accessible.name: text
                        }
                    }
                    ServerFingerprint {
                        objectName: "firstRunFingerprint"
                        visible: FirstRun.fingerprint.length > 0
                        width: parent.width
                        title: qsTr("Check the server's certificate")
                        text: FirstRun.fingerprintText
                        fingerprint: FirstRun.fingerprint
                        canTrust: !FirstRun.busy
                        onTrust: FirstRun.trustServer()
                    }
                }
                Card {
                    objectName: "firstRunCoordinator"
                    iconName: "world"
                    title: qsTr("Sign in through a Coordinator")
                    detail: qsTr("For several sites, or access from outside the network. Your organisation gives you the address.")
                    checked: FirstRun.connectMode === "coordinator"
                    onClicked: FirstRun.connectMode = "coordinator"
                    UiTextField {
                        objectName: "firstRunCoordinatorUrl"
                        width: parent.width
                        label: qsTr("Coordinator address")
                        placeholderText: "https://coordinator.example.com"
                        text: FirstRun.coordinatorUrl
                        onEdited: (t) => { FirstRun.connectMode = "coordinator"; FirstRun.coordinatorUrl = t }
                        onAccepted: FirstRun.next()
                    }
                }
            }

            // 2. Account
            Column {
                visible: FirstRun.step === 1
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.round(360 * Theme.scale)
                spacing: Theme.spaceS
                UiTextField { id: accountName; objectName: "firstRunUsername"; width: parent.width; label: qsTr("Username"); text: "admin" }
                UiTextField {
                    id: accountPassword
                    objectName: "firstRunPassword"
                    width: parent.width
                    label: qsTr("Password")
                    secret: true
                    errorText: FirstRun.needsSetupToken ? "" : FirstRun.errorText
                    onAccepted: FirstRun.signIn(accountName.text, accountPassword.text, setupToken.text)
                }
                Text {
                    visible: FirstRun.needsSetupToken
                    width: parent.width
                    text: FirstRun.setupTokenText
                    wrapMode: Text.Wrap
                    font.pixelSize: Theme.fontXs
                    color: Theme.textSecondary
                }
                UiTextField {
                    id: setupToken
                    objectName: "firstRunSetupToken"
                    visible: FirstRun.needsSetupToken
                    width: parent.width
                    label: qsTr("Setup token")
                    errorText: FirstRun.needsSetupToken ? FirstRun.errorText : ""
                    onAccepted: FirstRun.signIn(accountName.text, accountPassword.text, setupToken.text)
                }
            }

            // 3. Cameras
            // Made only for this step, so the Cameras dialog's form is the
            // only one the rest of the time.
            Loader {
                active: FirstRun.active && FirstRun.step === 2
                visible: active
                width: parent.width
                sourceComponent: CameraDiscoveryForm {
                    discovery: FirstRun.discovery
                }
            }

            Text {
                visible: FirstRun.step === 0 && FirstRun.errorText.length > 0
                anchors.horizontalCenter: parent.horizontalCenter
                text: FirstRun.errorText
                font.pixelSize: Theme.fontS
                color: Theme.danger
            }

            // Buttons
            Item {
                width: parent.width
                height: Theme.controlHeight
                Row {
                    spacing: Theme.spaceS
                    UiButton {
                        objectName: "firstRunBack"
                        visible: FirstRun.step === 1 || FirstRun.step === 2
                        variant: "ghost"
                        iconName: "arrow-left"
                        text: qsTr("Back")
                        onClicked: FirstRun.back()
                    }
                    UiButton {
                        objectName: "firstRunSkip"
                        visible: FirstRun.step < 3
                        variant: "ghost"
                        text: FirstRun.step === 0 ? qsTr("Skip for now") : qsTr("Skip")
                        onClicked: FirstRun.skip()
                    }
                }
                UiButton {
                    objectName: "firstRunContinue"
                    anchors.right: parent.right
                    variant: "primary"
                    iconName: "arrow-right"
                    text: FirstRun.continueText
                    enabled: FirstRun.canContinue
                    onClicked: FirstRun.step === 1 ? FirstRun.signIn(accountName.text, accountPassword.text, setupToken.text) : FirstRun.next()
                }
            }
        }
    }
}
