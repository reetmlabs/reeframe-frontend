// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick

// Above a grid that mixes sites: one banner per site that can't show video
// ("Depot East is offline since 09:12 · 1 tile in this layout · retrying"),
// at most two, then "+N more", which opens Sites in this layout. Texts and
// actions come from LayoutSites.
Column {
    id: root

    Repeater {
        model: LayoutSites.banners

        delegate: Rectangle {
            id: banner
            required property var modelData
            objectName: "siteBanner_" + banner.modelData.siteId

            width: root.width
            height: Theme.controlHeight + Theme.spaceXs
            color: banner.modelData.tone === "danger" ? Theme.dangerSoft : Theme.warningSoft
            Accessible.role: Accessible.AlertMessage
            Accessible.name: banner.modelData.text

            TblIcon {
                id: bannerIcon
                anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                source: "qrc:/tb/" + banner.modelData.icon + ".svg"
                size: Theme.iconS
                color: banner.modelData.tone === "danger" ? Theme.danger : Theme.warning
            }
            Text {
                anchors { left: bannerIcon.right; leftMargin: Theme.spaceS; right: bannerAction.left; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                text: banner.modelData.text
                font.pixelSize: Theme.fontS
                color: Theme.textPrimary
                elide: Text.ElideRight
            }
            ToolbarButton {
                id: bannerAction
                objectName: "siteBannerAction_" + banner.modelData.siteId
                anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                visible: banner.modelData.actionText.length > 0
                text: banner.modelData.actionText
                showText: true
                iconSize: 0
                onClicked: LayoutSites.runBannerAction(banner.modelData.siteId)
            }
        }
    }

    Rectangle {
        objectName: "siteBannersMore"
        width: root.width
        height: visible ? Theme.controlHeight : 0
        visible: LayoutSites.moreText.length > 0
        color: Theme.warningSoft
        ToolbarButton {
            anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
            text: LayoutSites.moreText
            Accessible.name: qsTr("%1 sites with problems, show all").arg(LayoutSites.moreText)
            showText: true
            iconSize: 0
            onClicked: LayoutSites.openPopup()
        }
    }
}
