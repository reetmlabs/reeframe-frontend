// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// The clip marked on the Search lanes: its range, the cameras with
// recordings in it, and Export, one file per camera into the exports
// folder. All state is Search and Jobs (C++).
Item {
    id: root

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
        x: Theme.spaceM
        width: parent.width - Theme.spaceM * 2
        spacing: Theme.spaceS

        Row {
            topPadding: Theme.spaceM
            spacing: Theme.spaceS
            TblIcon { source: "qrc:/tb/scissors.svg"; size: Theme.iconM; color: Theme.textPrimary; anchors.verticalCenter: parent.verticalCenter }
            Text {
                text: qsTr("Clip")
                font.pixelSize: Theme.fontL
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
        }
        Text {
            objectName: "searchClipText"
            width: parent.width
            wrapMode: Text.Wrap
            text: Search.clipText
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
        }

        SectionTitle { text: qsTr("Range") }
        UiTextField {
            objectName: "searchIn"
            width: parent.width
            label: qsTr("From")
            readOnly: true
            text: Search.inText
            placeholderText: qsTr("Press I at the cursor")
        }
        UiTextField {
            objectName: "searchOut"
            width: parent.width
            label: qsTr("To")
            readOnly: true
            text: Search.outText
            placeholderText: qsTr("Press O at the cursor")
        }
        Row {
            spacing: Theme.spaceS
            UiButton { text: qsTr("Set in"); iconName: "arrow-bar-right"; onClicked: Search.markIn() }
            UiButton { text: qsTr("Set out"); iconName: "arrow-bar-left"; onClicked: Search.markOut() }
            UiButton { objectName: "searchClear"; variant: "ghost"; text: qsTr("Clear"); visible: Search.hasIn || Search.hasOut; onClicked: Search.clearMarks() }
        }

        SectionTitle { text: qsTr("Cameras"); visible: Search.clipCameras.length > 0 }
        Flow {
            width: parent.width
            spacing: Theme.spaceXs
            Repeater {
                model: Search.clipCameras
                UiChip {
                    required property var modelData
                    text: modelData.name
                    removable: false
                }
            }
        }

        SectionTitle { text: qsTr("Export") }
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: qsTr("MP4, as recorded. Files are saved in %1.").arg(Jobs.folder)
            font.pixelSize: Theme.fontXs
            color: Theme.textTertiary
        }
        UiButton {
            objectName: "searchExportButton"
            variant: "primary"
            iconName: "download"
            text: Search.exportText
            enabled: Search.canExport
            toolTip: Search.exportReason
            onClicked: Search.exportClip()
        }
        Text {
            visible: !Search.canExport
            width: parent.width
            wrapMode: Text.Wrap
            text: Search.exportReason
            font.pixelSize: Theme.fontXs
            color: Theme.textTertiary
        }
    }
}
