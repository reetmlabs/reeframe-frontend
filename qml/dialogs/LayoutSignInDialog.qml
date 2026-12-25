// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// "Sign in to the sites in this layout": every site of the layout with its
// state. A signed-out site gets username and password inline; an offline one
// waits. Skip for now leaves those tiles signed out. In Coordinator mode one
// sign-in covers every site. Rows, states and errors come from LayoutSites,
// which closes the dialog once nobody is left to sign in.
Popup {
    id: root
    objectName: "layoutSignInDialog"

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(520, parent ? parent.width - Theme.spaceXl * 2 : 520)
    height: Math.min(implicitHeight, parent ? parent.height - Theme.spaceXl * 2 : implicitHeight)
    padding: 0
    closePolicy: Popup.CloseOnEscape
    visible: LayoutSites.signInOpen
    onClosed: LayoutSites.closeSignIn()

    background: Rectangle {
        color: Theme.surfaceCard
        border.color: Theme.border
        radius: Theme.radiusM
    }

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.5)
    }

    component Field: TextField {
        id: field
        height: 32
        color: Theme.textPrimary
        placeholderTextColor: Theme.textDisabled
        font.pixelSize: Theme.fontS
        leftPadding: Theme.spaceS
        selectionColor: Theme.accent
        Accessible.name: placeholderText
        background: Rectangle {
            color: Theme.surface
            border.color: field.activeFocus ? Theme.accent : Theme.border
            radius: Theme.radiusS
        }
    }

    contentItem: Column {
        padding: Theme.spaceXl
        spacing: Theme.spaceM

        Text {
            width: root.width - Theme.spaceXl * 2
            text: qsTr("Sign in to the sites in this layout")
            Accessible.role: Accessible.Heading
            Accessible.name: text
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontL
            font.weight: Font.Medium
            color: Theme.textPrimary
        }

        Text {
            width: root.width - Theme.spaceXl * 2
            text: LayoutSites.coordinatorMode
                  ? qsTr("One sign-in to the Coordinator covers every site.")
                  : qsTr("Each site has its own sign-in. Sites you skip keep their tiles signed out.")
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
        }

        ListView {
            id: list
            objectName: "layoutSignInList"
            width: root.width - Theme.spaceXl * 2
            // At least a row per site, so the rows exist before contentHeight is known.
            height: Math.min(Math.max(contentHeight, count * 56), 380)
            clip: true
            model: LayoutSites
            spacing: Theme.spaceS
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Sites in this layout")

            delegate: Rectangle {
                id: row
                objectName: "layoutSignInRow_" + siteId

                required property string siteId
                required property string siteTitle
                required property string siteStateText
                required property bool siteCanSignIn
                required property bool siteBusy
                required property string siteError
                required property string siteIcon
                required property string siteTone

                width: list.width
                height: column.implicitHeight + Theme.spaceM * 2
                radius: Theme.radiusS
                color: Theme.surface
                Accessible.role: Accessible.Grouping
                Accessible.name: qsTr("%1: %2").arg(row.siteTitle).arg(row.siteStateText)

                Column {
                    id: column
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.spaceM }
                    spacing: Theme.spaceS

                    Row {
                        spacing: Theme.spaceS
                        width: parent.width
                        TblIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            source: "qrc:/tb/" + row.siteIcon + ".svg"
                            size: Theme.iconS
                            color: row.siteTone === "ok" ? Theme.ok : row.siteTone === "danger" ? Theme.danger : Theme.warning
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - Theme.iconS - Theme.spaceS
                            text: qsTr("%1 · %2").arg(row.siteTitle).arg(row.siteStateText)
                            font.pixelSize: Theme.fontS
                            font.weight: Font.Medium
                            color: Theme.textPrimary
                            elide: Text.ElideRight
                        }
                    }

                    // Signed out: username and password inline. Narrow
                    // windows stack the fields.
                    Flow {
                        visible: row.siteCanSignIn
                        width: parent.width
                        spacing: Theme.spaceS
                        readonly property real fieldWidth: width >= 420 ? (width - signInButton.width - spacing * 2) / 2 : width

                        Field {
                            id: username
                            objectName: "layoutSignInUser_" + row.siteId
                            width: parent.fieldWidth
                            placeholderText: qsTr("Username")
                        }
                        Field {
                            id: password
                            objectName: "layoutSignInPassword_" + row.siteId
                            width: parent.fieldWidth
                            placeholderText: qsTr("Password")
                            echoMode: TextInput.Password
                            onAccepted: LayoutSites.signIn(row.siteId, username.text, password.text)
                        }
                        ToolbarButton {
                            id: signInButton
                            objectName: "layoutSignInButton_" + row.siteId
                            text: row.siteBusy ? qsTr("Signing in…") : qsTr("Sign in")
                            showText: true
                            iconName: "key"
                            enabled: !row.siteBusy
                            onClicked: LayoutSites.signIn(row.siteId, username.text, password.text)
                        }
                    }

                    Text {
                        objectName: "layoutSignInError_" + row.siteId
                        visible: row.siteError.length > 0
                        width: parent.width
                        text: row.siteError
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                        wrapMode: Text.Wrap
                        font.pixelSize: Theme.fontXs
                        color: Theme.danger
                    }
                }
            }
        }

        Row {
            layoutDirection: Qt.RightToLeft
            width: root.width - Theme.spaceXl * 2
            ToolbarButton {
                objectName: "layoutSignInSkip"
                text: qsTr("Skip for now")
                showText: true
                iconSize: 0
                onClicked: LayoutSites.closeSignIn()
            }
        }
    }
}
