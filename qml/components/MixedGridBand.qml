// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// Over a grid that mixes sites: the non-closable "Pro Feature, for testing
// only" label while the sites involved don't all report Pro, and the inline
// refusal when one more site would pass the limit. MultiSite decides both.
Column {
    id: root

    Rectangle {
        objectName: "mixedGridLabel"
        width: root.width
        height: visible ? Theme.controlHeight + Theme.spaceXs : 0
        visible: MultiSite.gridLabelVisible
        color: Theme.bgSelected
        Accessible.role: Accessible.StaticText
        Accessible.name: MultiSite.labelText

        Row {
            anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
            spacing: Theme.spaceS
            TblIcon { source: "qrc:/tb/crown.svg"; size: Theme.iconS; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
            Text {
                text: MultiSite.labelText
                font.pixelSize: Theme.fontS
                font.weight: Font.Medium
                color: Theme.textPrimary
                anchors.verticalCenter: parent.verticalCenter
            }
        }
        ToolbarButton {
            objectName: "mixedGridLearnMore"
            anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
            text: qsTr("Learn more")
            showText: true
            iconName: "external-link"
            onClicked: MultiSite.learnMore()
        }
    }

    ProNotice {
        objectName: "mixedGridNotice"
        width: root.width
        height: implicitHeight
        text: MultiSite.noticeText
        pro: true
        onLearnMore: MultiSite.learnMore()
        onDismissed: MultiSite.dismissNotice()
    }
}
