// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// "Sites in this layout", from the status bar while Live shows a layout that
// mixes sites: each site's state, how it is reached and who is signed in,
// with Sign in or Retry. Rows and texts come from LayoutSites.
Popup {
    id: root
    objectName: "layoutSitesPopup"

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(520, parent ? parent.width - Theme.spaceXl * 2 : 520)
    height: Math.min(implicitHeight, parent ? parent.height - Theme.spaceXl * 2 : implicitHeight)
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    visible: LayoutSites.popupOpen
    onClosed: LayoutSites.closePopup()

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
            text: qsTr("Sites in this layout")
            Accessible.role: Accessible.Heading
            Accessible.name: text
            font.pixelSize: Theme.fontL
            font.weight: Font.Medium
            color: Theme.textPrimary
        }

        Text {
            objectName: "layoutSitesSummary"
            width: root.width - Theme.spaceXl * 2
            text: LayoutSites.summaryText
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
        }

        ListView {
            id: list
            objectName: "layoutSitesList"
            width: root.width - Theme.spaceXl * 2
            // At least a row per site, so the rows exist before contentHeight is known.
            height: Math.min(Math.max(contentHeight, count * 56), 360)
            clip: true
            model: LayoutSites
            spacing: Theme.spaceXs
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Sites in this layout")

            delegate: Rectangle {
                id: row
                objectName: "layoutSiteRow_" + siteId

                required property string siteId
                required property string siteName
                required property string siteStateText
                required property string siteTitle
                required property string siteDetails
                required property bool siteCanSignIn
                required property bool siteCanRetry
                required property string siteIcon
                required property string siteTone
                required property string siteCode
                required property color siteColor

                width: list.width
                height: Math.max(56, details.implicitHeight + Theme.spaceS * 2)
                radius: Theme.radiusS
                color: Theme.surface
                Accessible.role: Accessible.ListItem
                Accessible.name: qsTr("%1: %2").arg(row.siteName).arg(row.siteStateText)

                SiteBadge {
                    id: rowBadge
                    anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                    code: row.siteCode
                    swatch: row.siteColor
                    size: 18
                }

                TblIcon {
                    id: stateIcon
                    anchors { left: rowBadge.right; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                    source: "qrc:/tb/" + row.siteIcon + ".svg"
                    size: Theme.iconS
                    color: row.siteTone === "ok" ? Theme.ok : row.siteTone === "danger" ? Theme.danger : Theme.warning
                }

                Column {
                    id: details
                    anchors { left: stateIcon.right; leftMargin: Theme.spaceM; right: actions.left; rightMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                    spacing: 2
                    Text {
                        width: parent.width
                        text: row.siteTitle
                        font.pixelSize: Theme.fontS
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width
                        text: row.siteStateText
                        font.pixelSize: Theme.fontXs
                        color: Theme.textSecondary
                        elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width
                        text: row.siteDetails
                        font.pixelSize: Theme.fontXs
                        color: Theme.textTertiary
                        elide: Text.ElideRight
                    }
                }

                Row {
                    id: actions
                    anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                    ToolbarButton {
                        objectName: "layoutSiteSignIn_" + row.siteId
                        visible: row.siteCanSignIn
                        text: qsTr("Sign in")
                        showText: true
                        iconName: "key"
                        onClicked: LayoutSites.openSignIn()
                    }
                    ToolbarButton {
                        objectName: "layoutSiteRetry_" + row.siteId
                        visible: row.siteCanRetry
                        text: qsTr("Retry")
                        showText: true
                        iconName: "refresh"
                        onClicked: LayoutSites.retry(row.siteId)
                    }
                }
            }
        }

        Row {
            layoutDirection: Qt.RightToLeft
            width: root.width - Theme.spaceXl * 2
            ToolbarButton {
                objectName: "layoutSitesClose"
                text: qsTr("Close")
                showText: true
                iconSize: 0
                onClicked: LayoutSites.closePopup()
            }
        }
    }
}
