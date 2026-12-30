// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick

import "../ui"

// Over the whole window while the active site's server isn't trusted:
// its certificate is new to the app, or changed since it was trusted.
// Nothing is sent to it until then. Sites stays reachable, to remove it.
Rectangle {
    id: root

    property var client: null

    color: Theme.bgWork
    Accessible.role: Accessible.Dialog
    Accessible.name: root.client ? root.client.trustTitle : ""

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }

    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - Theme.spaceXl * 2, Math.round(480 * Theme.scale))
        spacing: Theme.spaceL

        Item {
            width: parent.width
            height: trustLogo.height
            BrandLogo { id: trustLogo; anchors.horizontalCenter: parent.horizontalCenter }
        }

        ServerFingerprint {
            objectName: "serverTrust"
            width: parent.width
            title: root.client ? root.client.trustTitle : ""
            text: root.client ? root.client.trustText : ""
            fingerprint: root.client ? root.client.serverFingerprint : ""
            warning: root.client !== null && root.client.trust === "changed"
            canTrust: root.client !== null && root.client.trust === "unknown"
            onTrust: root.client.trustServer()
        }

        Row {
            spacing: Theme.spaceS
            UiButton {
                objectName: "serverTrustRetry"
                iconName: "refresh"
                text: qsTr("Try again")
                onClicked: root.client.checkHealth()
            }
            UiButton {
                objectName: "serverTrustSites"
                variant: "ghost"
                iconName: "world"
                text: qsTr("Open Sites")
                onClicked: Shell.currentArea = "sites"
            }
        }
    }
}
