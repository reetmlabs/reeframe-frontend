// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// The signed-in user's initials, opening a menu with sign in and sign out.
AbstractButton {
    id: root

    signal signInRequested()

    readonly property var activeClient: SiteManager.activeSiteId.length > 0
        ? SiteManager.clientForSite(SiteManager.activeSiteId) : null
    readonly property bool hasSession: root.activeClient !== null && root.activeClient.hasSession

    implicitWidth: Theme.controlHeight + Theme.spaceXs
    implicitHeight: Theme.controlHeight
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    text: qsTr("Account")
    Accessible.role: Accessible.Button
    Accessible.name: text

    onClicked: profilePopup.visible ? profilePopup.close() : profilePopup.open()

    background: Rectangle {
        radius: Theme.radiusS
        color: root.hovered || root.down ? Theme.bgHover : "transparent"
        border.width: root.visualFocus ? 2 : 0
        border.color: Theme.focus
    }

    contentItem: Item {
        Rectangle {
            anchors.centerIn: parent
            width: Theme.iconL + 4
            height: width
            radius: width / 2
            color: Theme.bgHover
            border.color: Theme.borderStrong

            Text {
                anchors.centerIn: parent
                text: root.hasSession ? root.activeClient.username.charAt(0).toUpperCase() : "?"
                font.pixelSize: Theme.fontXs
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }
        }
    }

    Popup {
        id: profilePopup
        objectName: "profilePopup"
        y: root.height + Theme.spaceXs
        x: root.width - width
        width: Theme.scale * 240
        padding: Theme.spaceM
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: Theme.bgRaised
            border.color: Theme.border
            radius: Theme.radiusM
        }

        contentItem: Column {
            spacing: Theme.spaceS

            Text {
                objectName: "profileUsernameText"
                text: root.hasSession ? root.activeClient.username : qsTr("Not signed in")
                font.pixelSize: Theme.fontM
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                width: parent.width
                elide: Text.ElideRight
            }

            Text {
                visible: root.hasSession && root.activeClient.role.length > 0
                text: root.hasSession ? root.activeClient.role : ""
                font.pixelSize: Theme.fontS
                color: Theme.textSecondary
            }

            Rectangle { width: parent.width; height: 1; color: Theme.border }

            Text {
                text: SiteManager.activeSiteName.length > 0 ? SiteManager.activeSiteName : qsTr("No active site")
                font.pixelSize: Theme.fontS
                color: Theme.textTertiary
                width: parent.width
                elide: Text.ElideRight
            }

            HoverButton {
                objectName: "profileSignInButton"
                width: parent.width
                // Coordinator mode only: brings back the Coordinator dialog
                // after cancelling it once.
                visible: CoordinatorManager.hasUnsignedConnection
                variant: "primary"
                text: qsTr("Sign in")
                onClicked: {
                    root.signInRequested()
                    profilePopup.close()
                }
            }

            HoverButton {
                objectName: "profileSignOutButton"
                width: parent.width
                visible: root.hasSession
                variant: "destructive"
                text: qsTr("Sign out")
                onClicked: {
                    // Coordinator mode signs out of the Coordinator; the site's
                    // client is rebuilt without a session.
                    if (SiteManager.activeSiteCoordinatorUrl.length > 0)
                        CoordinatorManager.logout(SiteManager.activeSiteCoordinatorUrl)
                    else
                        root.activeClient.logout()
                    profilePopup.close()
                }
            }
        }
    }
}
