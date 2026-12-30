// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// Cameras: the active site's cameras in a table, filtered by status in the
// side panel, edited in the inspector. Everything it shows and decides
// comes from Cameras (C++); this file only lays it out.
AreaLayout {
    id: root

    CommandAction { id: addCommand; commandId: "item.add" }
    CommandAction { id: deleteCommand; commandId: "item.delete" }

    toolbar: Component {
        Row {
            spacing: Theme.spaceXs
            ToolbarButton {
                objectName: "cameraAdd"
                command: addCommand
                text: qsTr("Add camera")
                showText: true
            }
            SearchBar {
                id: filterField
                objectName: "cameraFilter"
                width: 220 * Theme.scale
                height: Theme.controlHeight
                leftPadding: Theme.spaceXl + Theme.spaceXs
                placeholderText: qsTr("Filter cameras")
                Accessible.name: qsTr("Filter cameras")
                text: Cameras.query
                onTextEdited: Cameras.query = text
                FocusOnSignal { source: Cameras; signal: "filterFocusRequested"; target: filterField }
            }
            Rectangle {
                visible: Cameras.selectionCount > 0
                width: 1
                height: Theme.controlHeight - Theme.spaceS
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.border
            }
            ToolbarButton {
                objectName: "cameraEnable"
                visible: Cameras.selectionCount > 0
                enabled: Cameras.canWrite
                iconName: "player-play"
                text: Cameras.enableText
                showText: true
                onClicked: Cameras.enableSelected(true)
            }
            ToolbarButton {
                objectName: "cameraDisable"
                visible: Cameras.selectionCount > 0
                enabled: Cameras.canWrite
                iconName: "player-pause"
                text: Cameras.disableText
                showText: true
                onClicked: Cameras.enableSelected(false)
            }
            ToolbarButton {
                objectName: "cameraDelete"
                visible: Cameras.selectionCount > 0
                command: deleteCommand
                text: Cameras.deleteText
                showText: true
            }
        }
    }

    side: Component {
        Item {
            Text {
                id: heading
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.spaceM }
                text: qsTr("Status")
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
                Accessible.name: qsTr("Camera status")
                Repeater {
                    model: Cameras.sections
                    delegate: AbstractButton {
                        id: row
                        required property var modelData
                        readonly property bool selected: Cameras.status === row.modelData.sectionId
                        objectName: "cameraStatus_" + row.modelData.sectionId
                        width: parent.width
                        height: Theme.rowHeight
                        text: row.modelData.title
                        hoverEnabled: true
                        focusPolicy: Qt.TabFocus
                        Accessible.role: Accessible.ListItem
                        Accessible.name: row.text + ", " + row.modelData.count
                        Accessible.selected: row.selected
                        onClicked: Cameras.status = row.modelData.sectionId
                        background: Rectangle {
                            radius: Theme.radiusS
                            color: row.selected ? Theme.bgSelected : row.hovered ? Theme.bgHover : "transparent"
                            border.width: row.visualFocus ? 2 : 0
                            border.color: Theme.focus
                        }
                        contentItem: Item {
                            Rectangle {
                                id: dot
                                anchors { left: parent.left; leftMargin: Theme.spaceS + 4; verticalCenter: parent.verticalCenter }
                                width: 7
                                height: 7
                                radius: 3.5
                                visible: row.modelData.tone.length > 0
                                color: row.modelData.tone === "recording" ? Theme.danger
                                     : row.modelData.tone === "warning" ? Theme.warning : Theme.textTertiary
                            }
                            TblIcon {
                                anchors { left: parent.left; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                                visible: !dot.visible
                                source: "qrc:/tb/video.svg"
                                size: Theme.iconS
                                color: row.selected ? Theme.accent : Theme.textSecondary
                            }
                            Text {
                                anchors { left: parent.left; leftMargin: Theme.spaceS + Theme.iconS + Theme.spaceS
                                          right: count.left; verticalCenter: parent.verticalCenter }
                                text: row.text
                                font.pixelSize: Theme.fontM
                                color: row.selected ? Theme.accent : Theme.textPrimary
                                elide: Text.ElideRight
                            }
                            Text {
                                id: count
                                anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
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
    }

    inspector: Component {
        CameraInspector {}
    }

    UiTable {
        id: table
        objectName: "cameraTable"
        anchors.fill: parent
        anchors.margins: Theme.spaceS
        accessibleName: qsTr("Cameras")
        source: Cameras.rows
        emptyText: Cameras.emptyText
        columns: [
            { role: "statusText", title: qsTr("Status"), width: 130, toneRole: "statusTone" },
            { role: "cameraName", title: qsTr("Name"), width: 180 },
            { role: "cameraLocation", title: qsTr("Location"), width: 170 },
            { role: "modelText", title: qsTr("Model"), width: 150 },
            { role: "streamsText", title: qsTr("Streams"), width: 110 },
            { role: "motionText", title: qsTr("Motion"), width: 100 },
            { role: "liveStreamText", title: qsTr("Live view"), width: 90 }
        ]
        onSelectedRowsChanged: (rows) => Cameras.selectRows(rows)
        onActivated: Shell.inspectorVisible = true
    }

    CameraDialogs {}
}
