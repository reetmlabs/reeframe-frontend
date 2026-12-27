// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// The Events filter, then the selected event: its details, Acknowledge
// with an optional note, and its clip. All state is Events (C++).
Flickable {
    id: root
    contentHeight: column.implicitHeight + Theme.spaceL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    component SectionTitle: Text {
        font.pixelSize: Theme.fontXs
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.6
        color: Theme.textSecondary
        topPadding: Theme.spaceM
        Accessible.role: Accessible.Heading
    }

    Column {
        id: column
        x: Theme.spaceM
        width: root.width - Theme.spaceM * 2
        spacing: Theme.spaceS

        Item {
            width: parent.width
            height: filterTitle.implicitHeight
            SectionTitle { id: filterTitle; text: qsTr("Filter") }
            UiButton {
                objectName: "eventsReset"
                anchors { right: parent.right; bottom: parent.bottom }
                variant: "ghost"
                text: qsTr("Reset")
                visible: Events.filtered
                onClicked: Events.resetFilters()
            }
        }
        Text { text: qsTr("Time"); font.pixelSize: Theme.fontS; color: Theme.textSecondary }
        UiComboBox {
            objectName: "eventsRange"
            width: parent.width
            label: qsTr("Time")
            model: Events.ranges
            value: Events.range
            onChosen: (v) => Events.range = v
        }
        Text { text: qsTr("Cameras"); font.pixelSize: Theme.fontS; color: Theme.textSecondary }
        UiComboBox {
            objectName: "eventsCamera"
            width: parent.width
            label: qsTr("Cameras")
            model: Events.cameraChoices
            value: Events.cameraFilter
            onChosen: (v) => Events.cameraFilter = v
        }
        Text { text: qsTr("Types"); font.pixelSize: Theme.fontS; color: Theme.textSecondary }
        Flow {
            width: parent.width
            spacing: Theme.spaceXs
            Repeater {
                model: Events.typeChoices
                UiButton {
                    required property var modelData
                    objectName: "eventsType_" + modelData.value
                    toggle: true
                    checked: modelData.on
                    iconName: modelData.icon
                    text: modelData.text
                    onClicked: Events.toggleType(modelData.value)
                }
            }
        }

        Rectangle { width: parent.width; height: 1; color: Theme.border; visible: Events.hasSelection }

        Row {
            visible: Events.hasSelection
            topPadding: Theme.spaceS
            spacing: Theme.spaceS
            TblIcon {
                anchors.verticalCenter: parent.verticalCenter
                source: Events.selectedIcon.length > 0 ? "qrc:/tb/" + Events.selectedIcon + ".svg" : ""
                size: Theme.iconM
                color: Theme.textPrimary
            }
            Text {
                text: Events.selectedTitle
                font.pixelSize: Theme.fontL
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
        }
        Repeater {
            model: Events.selectedDetails
            Row {
                required property var modelData
                width: column.width
                spacing: Theme.spaceS
                Accessible.role: Accessible.StaticText
                Accessible.name: modelData.label + ": " + modelData.value
                Text {
                    width: parent.width * 0.32
                    text: modelData.label
                    font.pixelSize: Theme.fontS
                    color: Theme.textSecondary
                }
                Text {
                    width: parent.width * 0.68 - parent.spacing
                    text: modelData.value
                    wrapMode: Text.Wrap
                    font.pixelSize: Theme.fontS
                    color: modelData.tone === "danger" ? Theme.danger : modelData.tone === "warning" ? Theme.warning : Theme.textPrimary
                }
            }
        }

        SectionTitle { visible: Events.hasSelection && !Events.selectedSeen; text: qsTr("Acknowledge") }
        TextArea {
            id: note
            objectName: "eventNote"
            visible: Events.hasSelection && !Events.selectedSeen
            enabled: Events.canAcknowledge
            width: parent.width
            height: Math.round(64 * Theme.scale)
            wrapMode: TextArea.Wrap
            placeholderText: qsTr("Add a note (optional)")
            placeholderTextColor: Theme.textTertiary
            color: Theme.textPrimary
            font.pixelSize: Theme.fontS
            Accessible.name: qsTr("Note")
            background: Rectangle {
                color: Theme.bgWork
                radius: Theme.radiusS
                border.color: note.activeFocus ? Theme.focus : Theme.border
                border.width: note.activeFocus ? 2 : 1
            }
        }
        Text {
            visible: text.length > 0
            width: parent.width
            text: Events.acknowledgeReason
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontXs
            color: Theme.textTertiary
        }
        Flow {
            visible: Events.hasSelection
            width: parent.width
            spacing: Theme.spaceS
            UiButton {
                objectName: "eventAcknowledge"
                visible: !Events.selectedSeen
                variant: "primary"
                iconName: "check"
                text: qsTr("Acknowledge")
                enabled: Events.canAcknowledge
                onClicked: {
                    Events.acknowledge(note.text)
                    note.clear()
                }
            }
            UiButton {
                objectName: "eventExport"
                visible: Events.playCameraId.length > 0
                iconName: "download"
                text: qsTr("Export clip")
                onClicked: Events.exportClip()
            }
        }
        Row {
            visible: Events.exportText.length > 0
            spacing: Theme.spaceS
            Text {
                objectName: "eventExportState"
                anchors.verticalCenter: parent.verticalCenter
                text: Events.exportText
                font.pixelSize: Theme.fontS
                color: Theme.textSecondary
            }
            UiButton {
                objectName: "eventExportSave"
                visible: Events.canSaveExport
                text: qsTr("Save file")
                onClicked: Events.saveExport()
            }
        }
    }
}
