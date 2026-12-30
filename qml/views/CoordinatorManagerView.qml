// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick

// The one Coordinator this app signs in to: its sign-in, and the endpoints
// it is reached at, shown as connection details rather than accounts. In
// direct mode it offers the switch; with no mode yet, Add Coordinator.
Item {
    id: root

    readonly property bool coordinatorMode: Connection.mode === "coordinator"
    readonly property var client: root.coordinatorMode ? CoordinatorManager.clientFor(CoordinatorManager.activeEndpoint) : null

    // ----- Header -----
    Rectangle {
        id: header
        height: 44
        color: "transparent"
        anchors { left: parent.left; right: parent.right; top: parent.top }

        Text {
            text: root.coordinatorMode ? qsTr("Coordinator · %1").arg(Connection.coordinatorName)
                                       : qsTr("Coordinator")
            Accessible.role: Accessible.Heading
            Accessible.name: text
            font.pixelSize: Theme.fontM
            font.weight: Font.Medium
            color: Theme.textPrimary
            elide: Text.ElideRight
            anchors { left: parent.left; leftMargin: Theme.spaceL; right: headerActions.left; rightMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
        }

        Row {
            id: headerActions
            anchors { right: parent.right; rightMargin: Theme.spaceL; verticalCenter: parent.verticalCenter }
            spacing: Theme.spaceXs
            visible: root.coordinatorMode

            ToolbarButton {
                objectName: "addEndpointButton"
                text: qsTr("Add endpoint")
                showText: true
                iconName: "plus"
                onClicked: Connection.openEndpointDialog()
            }
            ToolbarButton {
                objectName: "changeCoordinatorButton"
                text: qsTr("Change Coordinator…")
                showText: true
                iconSize: 0
                onClicked: Connection.requestChangeCoordinator()
            }
            ToolbarButton {
                objectName: "useDirectSitesButton"
                text: qsTr("Use direct sites instead…")
                showText: true
                iconSize: 0
                onClicked: Connection.requestSwitchToDirect()
            }
        }

        Rectangle {
            height: 1
            color: Theme.border
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        }
    }

    // ----- Sign-in -----
    Rectangle {
        id: signInRow
        visible: root.coordinatorMode
        height: visible ? 52 : 0
        color: "transparent"
        anchors { left: parent.left; right: parent.right; top: header.bottom }

        Column {
            anchors { left: parent.left; leftMargin: Theme.spaceL; right: signInActions.left; rightMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
            spacing: 2
            Text {
                objectName: "coordinatorSessionLabel"
                text: CoordinatorManager.hasUnsignedConnection ? qsTr("Not signed in")
                    : root.client ? qsTr("Signed in as %1").arg(root.client.username) : ""
                font.pixelSize: Theme.fontS
                font.weight: Font.Medium
                color: CoordinatorManager.hasUnsignedConnection ? Theme.textDisabled : Theme.success
            }
            Text {
                text: qsTr("One sign-in covers every site and endpoint of this Coordinator.")
                font.pixelSize: Theme.fontXs
                color: Theme.textSecondary
                elide: Text.ElideRight
                width: parent.width
            }
        }

        Row {
            id: signInActions
            anchors { right: parent.right; rightMargin: Theme.spaceL; verticalCenter: parent.verticalCenter }
            spacing: Theme.spaceXs

        // Ends every session of the user, so it asks first and is kept apart
        // from the plain Sign out, which only signs this app out.
        ToolbarButton {
            objectName: "signOutAllDevicesButton"
            visible: !CoordinatorManager.hasUnsignedConnection
            text: qsTr("Sign out on all devices…")
            showText: true
            iconSize: 0
            onClicked: Connection.requestSignOutAllDevices()
        }

        ToolbarButton {
            id: signInButton
            objectName: "coordinatorSignInButton"
            text: CoordinatorManager.hasUnsignedConnection ? qsTr("Sign in") : qsTr("Sign out")
            showText: true
            iconName: CoordinatorManager.hasUnsignedConnection ? "key" : "logout"
            onClicked: {
                if (CoordinatorManager.hasUnsignedConnection) {
                    loginDialog.coordinatorUrl = CoordinatorManager.activeEndpoint
                    loginDialog.client = root.client
                    loginDialog.open()
                } else {
                    CoordinatorManager.logout()
                }
            }
        }
        }

        Rectangle {
            height: 1
            color: Theme.border
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        }
    }

    Text {
        id: endpointsHeading
        visible: root.coordinatorMode
        text: qsTr("Endpoints")
        Accessible.role: Accessible.Heading
        Accessible.name: text
        font.pixelSize: Theme.fontXs
        font.weight: Font.Medium
        color: Theme.textSecondary
        topPadding: Theme.spaceM
        bottomPadding: Theme.spaceXs
        anchors { left: parent.left; leftMargin: Theme.spaceL; top: signInRow.bottom }
    }

    // ----- Endpoints of the deployment -----
    ListView {
        id: list
        model: root.coordinatorMode ? CoordinatorManager : null
        clip: true
        anchors { left: parent.left; right: parent.right; top: endpointsHeading.bottom; bottom: parent.bottom }
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Endpoints")

        delegate: Rectangle {
            id: row
            objectName: "coordinatorRow_" + url

            required property string url
            required property bool active

            width: list.width
            height: 40
            color: "transparent"
            Accessible.role: Accessible.ListItem
            Accessible.name: row.active ? qsTr("%1, in use").arg(row.url) : row.url

            TblIcon {
                id: endpointIcon
                anchors { left: parent.left; leftMargin: Theme.spaceL; verticalCenter: parent.verticalCenter }
                source: "qrc:/tb/server.svg"
                size: Theme.iconS
                color: row.active ? Theme.accent : Theme.textSecondary
            }
            Text {
                anchors { left: endpointIcon.right; leftMargin: Theme.spaceS; right: inUse.left; rightMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                text: row.url
                font.pixelSize: Theme.fontS
                color: Theme.textPrimary
                elide: Text.ElideMiddle
            }
            Text {
                id: inUse
                anchors { right: removeButton.left; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                visible: row.active
                text: qsTr("In use")
                font.pixelSize: Theme.fontXs
                color: Theme.accent
            }
            ToolbarButton {
                id: removeButton
                anchors { right: parent.right; rightMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                visible: CoordinatorManager.count > 1
                text: qsTr("Remove endpoint %1").arg(row.url)
                iconName: "x"
                onClicked: Connection.removeEndpoint(row.url)
            }
        }
    }

    // Declared after the ListView above so it stacks on top.
    EmptyState {
        objectName: "coordinatorEmptyState"
        visible: !root.coordinatorMode
        anchors.centerIn: parent
        icon: "qrc:/tb/broadcast.svg"
        title: Connection.mode === "direct" ? qsTr("This app connects to its sites directly")
                                             : qsTr("No Coordinator")
        message: Connection.mode === "direct"
                 ? qsTr("To reach sites through a Coordinator instead, the direct sites are removed from this app first.")
                 : qsTr("Sign in through a Coordinator to reach all its sites with one sign-in.")
        actionText: Connection.mode === "direct" ? qsTr("Use a Coordinator instead…")
                                                 : qsTr("+ Add Coordinator")
        onActionClicked: Connection.requestAddCoordinator()
    }

    // ----- Dialogs -----
    AddCoordinatorDialog {
        id: addDialog
        visible: Connection.pendingAdd === "coordinator"
        onClosed: Connection.clearPendingAdd()
    }

    AddEndpointDialog {}

    CoordinatorLoginDialog {
        id: loginDialog
    }
}
