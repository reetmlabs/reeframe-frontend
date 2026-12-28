// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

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

            // With several sites: every site, signed in or still missing.
            Rectangle { visible: AccountSites.count > 1; width: parent.width; height: 1; color: Theme.border }

            Text {
                objectName: "accountSitesSummary"
                visible: AccountSites.count > 1
                text: AccountSites.summaryText
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                font.pixelSize: Theme.fontS
                font.weight: Font.Medium
                color: AccountSites.missingCount > 0 ? Theme.warning : Theme.textSecondary
                width: parent.width
                elide: Text.ElideRight
            }

            Repeater {
                model: AccountSites.count > 1 ? AccountSites : null

                delegate: Item {
                    id: siteRow
                    required property string siteId
                    required property string siteName
                    required property bool siteSignedIn
                    required property string siteStateText
                    required property bool siteActive

                    objectName: "accountSite_" + siteRow.siteId
                    width: parent ? parent.width : 0
                    height: Math.max(siteText.implicitHeight, siteSignIn.height)
                    Accessible.role: Accessible.ListItem
                    Accessible.name: qsTr("%1: %2").arg(siteRow.siteName).arg(siteRow.siteStateText)

                    Column {
                        id: siteText
                        anchors { left: parent.left; right: siteSignIn.left; rightMargin: Theme.spaceXs; verticalCenter: parent.verticalCenter }
                        Text {
                            width: parent.width
                            text: siteRow.siteName
                            font.pixelSize: Theme.fontS
                            font.weight: siteRow.siteActive ? Font.DemiBold : Font.Normal
                            color: Theme.textPrimary
                            elide: Text.ElideRight
                        }
                        Text {
                            width: parent.width
                            text: siteRow.siteStateText
                            font.pixelSize: Theme.fontXs
                            color: siteRow.siteSignedIn ? Theme.textTertiary : Theme.warning
                            elide: Text.ElideRight
                        }
                    }
                    ToolbarButton {
                        id: siteSignIn
                        objectName: "accountSiteSignIn_" + siteRow.siteId
                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        visible: !siteRow.siteSignedIn
                        width: visible ? implicitWidth : 0
                        text: qsTr("Sign in")
                        Accessible.name: qsTr("Sign in to %1").arg(siteRow.siteName)
                        showText: true
                        iconSize: 0
                        onClicked: {
                            LayoutSites.openSignIn(siteRow.siteId)
                            profilePopup.close()
                        }
                    }
                }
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
