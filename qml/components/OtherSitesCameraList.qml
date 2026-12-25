// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// The cameras of the other sites, grouped by site, under the active site's
// list. Each camera can be dragged onto the grid like an active-site one;
// SiteCameras fetches them through each site's own session. A site that
// lists nothing says why, with Sign in for a signed-out site.
Item {
    id: root
    objectName: "otherSitesCameraList"

    // Matches the camera list's search field.
    property string filterText: ""

    implicitHeight: heading.height + list.contentHeight

    Rectangle {
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 1
        color: Theme.border
    }

    Text {
        id: heading
        text: qsTr("Other sites")
        Accessible.role: Accessible.Heading
        Accessible.name: text
        font.pixelSize: Theme.fontXs
        font.weight: Font.Medium
        color: Theme.textSecondary
        topPadding: Theme.spaceS
        bottomPadding: Theme.spaceXs
        anchors { left: parent.left; leftMargin: Theme.spaceS; top: parent.top }
    }

    ListView {
        id: list
        objectName: "otherSitesList"
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Cameras of other sites")
        model: SiteCameras
        clip: true
        // Global search reveals another site's camera: the list scrolls to it.
        currentIndex: SiteCameras.revealedRow
        anchors { left: parent.left; right: parent.right; top: heading.bottom; bottom: parent.bottom }

        // Grouped by site id, so two sites with the same name stay apart.
        section.property: "siteId"
        section.delegate: Item {
            id: sectionItem
            required property string section
            readonly property var badge: SiteFacts.badges[sectionItem.section] ?? ({ code: "" })
            readonly property string siteName: SiteCameras.siteNames[sectionItem.section] ?? ""
            objectName: "otherSiteSection_" + sectionItem.section
            width: list.width
            height: 28
            Accessible.role: Accessible.Heading
            Accessible.name: sectionItem.siteName
            SiteBadge {
                id: siteBadge
                objectName: "otherSiteBadge"
                anchors { left: parent.left; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                visible: sectionItem.badge.code.length > 0
                code: sectionItem.badge.code
                swatch: sectionItem.badge.color ?? Theme.textTertiary
                size: 16
            }
            TblIcon {
                id: siteIcon
                anchors { left: parent.left; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                visible: !siteBadge.visible
                source: "qrc:/tb/building.svg"
                size: Theme.iconS
                color: Theme.textSecondary
            }
            Text {
                anchors { left: siteBadge.visible ? siteBadge.right : siteIcon.right; leftMargin: Theme.spaceXs; right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                text: sectionItem.siteName
                font.pixelSize: Theme.fontS
                font.weight: Font.Medium
                color: Theme.textPrimary
                elide: Text.ElideRight
            }
        }

        delegate: Rectangle {
            id: row
            objectName: "otherSiteCameraRow_" + row.siteId + "_" + row.cameraId

            required property string siteId
            required property string siteName
            required property string siteState
            required property string siteStateText
            required property string cameraId
            required property string cameraName
            required property bool cameraRecording
            required property bool revealed

            readonly property bool isCamera: row.cameraId.length > 0

            width: list.width
            visible: !row.isCamera || root.filterText.length === 0
                     || row.cameraName.toLowerCase().includes(root.filterText.toLowerCase())
            height: visible ? (row.isCamera ? 36 : 44) : 0
            color: row.revealed ? Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.25)
                 : rowHover.hovered && row.isCamera ? Theme.surfaceHover : "transparent"
            opacity: cardDrag.active ? 0.6 : 1.0
            Accessible.role: Accessible.ListItem
            Accessible.name: row.isCamera ? qsTr("%1, %2").arg(row.cameraName).arg(row.siteName)
                                          : qsTr("%1: %2").arg(row.siteName).arg(row.siteStateText)

            HoverHandler { id: rowHover }

            // Same drag channel as the active site's rows, plus the site.
            DragHandler {
                id: cardDrag
                target: null
                enabled: row.isCamera
                onActiveChanged: {
                    if (active) {
                        DragSession.siteId = row.siteId
                        DragSession.cameraId = row.cameraId
                        DragSession.cameraName = row.cameraName
                    }
                    DragSession.active = active
                }
            }
            Binding {
                target: DragSession
                property: "globalX"
                value: cardDrag.centroid.scenePosition.x
                when: cardDrag.active
                restoreMode: Binding.RestoreNone
            }
            Binding {
                target: DragSession
                property: "globalY"
                value: cardDrag.centroid.scenePosition.y
                when: cardDrag.active
                restoreMode: Binding.RestoreNone
            }

            TblIcon {
                id: camIcon
                visible: row.isCamera
                anchors { left: parent.left; leftMargin: Theme.spaceL; verticalCenter: parent.verticalCenter }
                source: "qrc:/tb/camera-filled.svg"
                size: Theme.iconS
                color: row.siteState === "offline" ? Theme.textDisabled : Theme.textSecondary
            }
            Text {
                visible: row.isCamera
                anchors { left: camIcon.right; leftMargin: Theme.spaceS; right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                text: row.cameraName
                font.pixelSize: Theme.fontS
                color: row.siteState === "offline" ? Theme.textDisabled : Theme.textPrimary
                elide: Text.ElideRight
            }

            Text {
                visible: !row.isCamera
                anchors { left: parent.left; leftMargin: Theme.spaceL; right: openSite.left; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                text: row.siteStateText
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                font.pixelSize: Theme.fontXs
                color: Theme.textSecondary
            }
            ToolbarButton {
                id: openSite
                visible: !row.isCamera && row.siteState === "signedOut"
                anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                objectName: "otherSiteSignIn_" + row.siteId
                text: qsTr("Sign in")
                Accessible.name: qsTr("Sign in to %1").arg(row.siteName)
                showText: true
                iconSize: 0
                onClicked: LayoutSites.openSignIn(row.siteId)
            }
        }
    }
}
