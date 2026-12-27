// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// The sections of an area in its side panel, such as Pipelines, Sources and
// Destinations in Automation. The open section is Shell.sections[area].
Item {
    id: root

    property string area: ""
    property string title: ""
    // [{ sectionId, title, icon, count }]; count < 0 hides it. An entry
    // with heading: true is a group caption, such as Directory.
    property var sections: []
    readonly property string current: Shell.sections[root.area] || (root.sections.length > 0 ? root.sections[0].sectionId : "")

    Text {
        id: heading
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.spaceM }
        text: root.title
        font.pixelSize: Theme.fontXs
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.6
        color: Theme.textSecondary
        Accessible.role: Accessible.Heading
    }

    Column {
        anchors { left: parent.left; right: parent.right; top: heading.bottom; topMargin: Theme.spaceS; margins: Theme.spaceS }
        spacing: 2

        Accessible.role: Accessible.List
        Accessible.name: root.title

        Repeater {
            model: root.sections

            delegate: AbstractButton {
                id: row
                required property var modelData
                readonly property bool selected: root.current === row.modelData.sectionId
                readonly property bool caption: row.modelData.heading === true
                width: parent.width
                height: caption ? Theme.rowHeight + Theme.spaceM : Theme.rowHeight
                enabled: !caption
                text: row.modelData.title
                hoverEnabled: true
                focusPolicy: Qt.TabFocus
                objectName: "section_" + row.modelData.sectionId

                Accessible.role: row.caption ? Accessible.Heading : Accessible.ListItem
                Accessible.name: row.text
                Accessible.selected: row.selected

                onClicked: Shell.setSection(root.area, row.modelData.sectionId)

                background: Rectangle {
                    radius: Theme.radiusS
                    color: row.caption ? "transparent" : row.selected ? Theme.bgSelected : row.hovered ? Theme.bgHover : "transparent"
                    border.width: row.visualFocus ? 2 : 0
                    border.color: Theme.focus
                }

                contentItem: Item {
                    Text {
                        visible: row.caption
                        anchors { left: parent.left; leftMargin: Theme.spaceXs; bottom: parent.bottom; bottomMargin: Theme.spaceXs }
                        text: row.text
                        font.pixelSize: Theme.fontXs
                        font.weight: Font.DemiBold
                        font.capitalization: Font.AllUppercase
                        font.letterSpacing: 0.6
                        color: Theme.textSecondary
                    }
                    TblIcon {
                        id: rowIcon
                        visible: !row.caption
                        anchors { left: parent.left; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                        source: "qrc:/tb/" + row.modelData.icon + ".svg"
                        size: Theme.iconS
                        color: row.selected ? Theme.accent : Theme.textSecondary
                    }
                    Text {
                        visible: !row.caption
                        anchors { left: rowIcon.right; leftMargin: Theme.spaceS; right: countText.left; verticalCenter: parent.verticalCenter }
                        text: row.text
                        font.pixelSize: Theme.fontM
                        color: row.selected ? Theme.accent : Theme.textPrimary
                        elide: Text.ElideRight
                    }
                    Text {
                        id: countText
                        anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                        visible: !row.caption && row.modelData.count >= 0
                        text: row.modelData.count
                        font.pixelSize: Theme.fontXs
                        font.features: { "tnum": 1 }
                        color: Theme.textTertiary
                    }
                }
            }
        }
    }
}
