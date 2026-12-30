// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtMultimedia

import "../ui"

// Search: the query in the side panel (time range, cameras, event types),
// one lane per camera with recordings and events over the range, a preview
// player, and the clip to export in the inspector. Everything is Search (C++).
AreaLayout {
    id: root

    CommandAction { id: markInCommand; commandId: "mark.in" }
    CommandAction { id: markOutCommand; commandId: "mark.out" }
    CommandAction { id: exportCommand; commandId: "clip.export" }

    toolbar: Component {
        Row {
            spacing: Theme.spaceXs
            ToolbarButton {
                id: rangeButton
                objectName: "searchRange"
                iconName: "calendar"
                text: Search.rangeText
                showText: true
                onClicked: Search.pickerOpen = true
                Popup {
                    y: rangeButton.height + Theme.spaceXs
                    visible: Search.pickerOpen
                    onClosed: Search.pickerOpen = false
                    padding: Theme.spaceM
                    background: Rectangle { color: Theme.bgRaised; border.color: Theme.border; radius: Theme.radiusM }
                    TimeRangePicker {
                        model: Search.range
                        onCanceled: Search.pickerOpen = false
                    }
                }
            }
            ToolbarButton { objectName: "searchMarkIn"; command: markInCommand; showText: true }
            ToolbarButton { objectName: "searchMarkOut"; command: markOutCommand; showText: true }
            ToolbarButton { objectName: "searchExport"; command: exportCommand; showText: true }
        }
    }

    component SectionTitle: Text {
        font.pixelSize: Theme.fontXs
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.6
        color: Theme.textSecondary
        Accessible.role: Accessible.Heading
    }

    side: Component {
        Column {
            spacing: Theme.spaceS
            padding: Theme.spaceM
            SectionTitle { text: qsTr("Time range") }
            UiSegmentedControl {
                objectName: "searchPreset"
                accessibleName: qsTr("Time range")
                options: [qsTr("1 h"), qsTr("Today"), qsTr("Yesterday"), qsTr("Custom")]
                currentIndex: Search.preset === "last1h" ? 0 : Search.preset === "today" ? 1
                            : Search.preset === "yesterday" ? 2 : 3
                onActivated: (i) => i === 3 ? Search.pickerOpen = true
                                            : Search.choosePreset(["last1h", "today", "yesterday"][i])
            }
            Item { width: 1; height: Theme.spaceS }
            Item {
                width: parent.width - parent.padding * 2
                height: camerasTitle.implicitHeight
                SectionTitle { id: camerasTitle; text: qsTr("Cameras") }
                Text {
                    anchors.right: parent.right
                    text: Search.camerasText
                    font.pixelSize: Theme.fontXs
                    color: Theme.textTertiary
                }
            }
            UiTree {
                objectName: "searchCameras"
                width: parent.width - parent.padding * 2
                height: Math.min(Math.max(Search.cameras.rowCount(), 3), 10) * Theme.rowHeight
                accessibleName: qsTr("Cameras to search")
                model: Search.cameras
            }
            Item { width: 1; height: Theme.spaceS }
            SectionTitle { text: qsTr("Event types") }
            Flow {
                width: parent.width - parent.padding * 2
                spacing: Theme.spaceXs
                Repeater {
                    model: Search.typeChoices
                    UiButton {
                        required property var modelData
                        objectName: "searchType_" + modelData.value
                        toggle: true
                        checked: modelData.on
                        iconName: modelData.icon
                        text: modelData.text
                        onClicked: Search.toggleType(modelData.value)
                    }
                }
            }
        }
    }

    inspector: Component {
        SearchInspector {}
    }

    // Lanes on top, the preview below.
    Item {
        id: work
        anchors.fill: parent
        readonly property real labelWidth: Math.round(150 * Theme.scale)
        readonly property real laneHeight: Math.round(30 * Theme.scale)

        Item {
            id: scale
            anchors { left: parent.left; leftMargin: work.labelWidth; right: parent.right; rightMargin: Theme.spaceM; top: parent.top }
            height: Theme.controlHeight
            Repeater {
                model: Search.ticks
                Text {
                    required property var modelData
                    x: modelData.fraction * scale.width - width / 2
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.text
                    font.pixelSize: Theme.fontXs
                    font.features: { "tnum": 1 }
                    color: Theme.textTertiary
                }
            }
        }

        Flickable {
            id: laneArea
            anchors { left: parent.left; right: parent.right; top: scale.bottom }
            height: Math.min(contentHeight, parent.height * 0.4)
            contentHeight: Math.max(lanesColumn.height, work.laneHeight * 2)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            Column {
                id: lanesColumn
                width: laneArea.width
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Camera lanes")
                Repeater {
                    model: Search.lanes
                    delegate: Item {
                        id: lane
                        required property int index
                        required property string cameraId
                        required property string name
                        required property var spans
                        required property var markers
                        required property bool preview
                        objectName: "lane_" + cameraId
                        width: lanesColumn.width
                        height: work.laneHeight
                        Accessible.role: Accessible.ListItem
                        Accessible.name: lane.name
                        Accessible.description: qsTr("%1 recordings, %2 events").arg(lane.spans.length).arg(lane.markers.length)
                        Accessible.selected: lane.preview
                        Rectangle {
                            anchors.fill: parent
                            color: lane.preview ? Theme.bgSelected : "transparent"
                        }
                        Row {
                            x: Theme.spaceM
                            width: work.labelWidth - Theme.spaceM * 2
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Theme.spaceXs
                            TblIcon { source: "qrc:/tb/video.svg"; size: Theme.iconS; color: Theme.textSecondary; anchors.verticalCenter: parent.verticalCenter }
                            Text {
                                width: parent.width - Theme.iconS - parent.spacing
                                text: lane.name
                                elide: Text.ElideRight
                                font.pixelSize: Theme.fontS
                                color: Theme.textPrimary
                            }
                        }
                        Item {
                            id: track
                            x: work.labelWidth
                            width: parent.width - work.labelWidth - Theme.spaceM
                            height: parent.height
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width
                                height: 8
                                radius: 2
                                color: Theme.bgHover
                            }
                            Repeater {
                                model: lane.spans
                                Rectangle {
                                    required property var modelData
                                    x: modelData.from * track.width
                                    width: Math.max(1, modelData.width * track.width)
                                    y: (track.height - height) / 2
                                    height: 8
                                    radius: 2
                                    color: Theme.ok
                                    opacity: 0.55
                                }
                            }
                            Repeater {
                                model: lane.markers
                                Rectangle {
                                    required property var modelData
                                    x: modelData.fraction * track.width - 1
                                    y: (track.height - height) / 2
                                    width: 2
                                    height: 16
                                    color: modelData.tone === "warning" ? Theme.warning : Theme.accent
                                }
                            }
                        }
                    }
                }
            }

            // Clicks seek and pick the preview camera; a drag marks a range.
            MouseArea {
                id: laneMouse
                objectName: "laneMouse"
                x: work.labelWidth
                width: lanesColumn.width - work.labelWidth - Theme.spaceM
                height: lanesColumn.height
                property real pressX: 0
                property bool dragged: false
                onPressed: (mouse) => { pressX = mouse.x; dragged = false }
                onPositionChanged: (mouse) => {
                    if (Math.abs(mouse.x - pressX) > 6) {
                        dragged = true
                        Search.markRange(pressX / width, mouse.x / width)
                    }
                }
                onReleased: (mouse) => {
                    if (!dragged)
                        Search.seekAt(mouse.x / width, Math.floor(mouse.y / work.laneHeight))
                }
            }

            // The clip, then the cursor, over the lanes.
            Rectangle {
                visible: Search.hasIn && Search.hasOut
                x: work.labelWidth + Search.inFraction * laneMouse.width
                width: (Search.outFraction - Search.inFraction) * laneMouse.width
                height: lanesColumn.height
                color: Theme.accent
                opacity: 0.15
                border.color: Theme.accent
            }
            Rectangle {
                visible: Search.lanes.rowCount() > 0
                x: work.labelWidth + Search.cursorFraction * laneMouse.width
                width: 2
                height: lanesColumn.height
                color: Theme.accent
            }
        }

        Text {
            objectName: "searchEmpty"
            anchors { horizontalCenter: laneArea.horizontalCenter; top: laneArea.top; topMargin: Theme.spaceL }
            visible: text.length > 0
            text: Search.emptyText
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
        }

        Rectangle {
            id: previewHeader
            anchors { left: parent.left; right: parent.right; top: laneArea.bottom; topMargin: Theme.spaceS }
            height: Theme.controlHeight
            color: "transparent"
            Rectangle { width: parent.width; height: 1; color: Theme.border }
            Text {
                objectName: "searchPreviewTitle"
                anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                text: Search.previewName.length > 0 ? qsTr("Preview  %1  %2").arg(Search.previewName).arg(Search.cursorText) : qsTr("Preview")
                font.pixelSize: Theme.fontS
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }
        }

        Rectangle {
            id: player
            anchors { left: parent.left; right: parent.right; top: previewHeader.bottom; bottom: transport.top; margins: Theme.spaceS }
            color: "black"
            radius: Theme.radiusS
            VideoOutput {
                id: previewVideo
                anchors.fill: parent
            }
            RecordingPlayback {
                id: previewPlayback
                cameraId: Search.previewCameraId
                videoSink: previewVideo.videoSink
                active: Search.previewCameraId.length > 0 && root.visible
                instant: Search.previewInstant
                playing: Search.playing
                rate: 1
            }
            Text {
                anchors.centerIn: parent
                visible: text.length > 0
                text: previewPlayback.state === "gap" ? qsTr("No recording at this time.")
                    : previewPlayback.state === "error" ? qsTr("The recording could not be played.")
                    : Search.previewCameraId.length === 0 ? qsTr("Click a lane to preview it.") : ""
                font.pixelSize: Theme.fontS
                color: "#d0d4da"
            }
        }

        Row {
            id: transport
            anchors { left: parent.left; leftMargin: Theme.spaceM; bottom: parent.bottom; bottomMargin: Theme.spaceS }
            height: Theme.controlHeight
            spacing: Theme.spaceS
            UiButton {
                objectName: "searchPlay"
                variant: "ghost"
                iconName: Search.playing ? "player-pause" : "player-play"
                toolTip: Search.playing ? qsTr("Pause  Space") : qsTr("Play  Space")
                onClicked: Search.togglePlay()
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Search.cursorText
                font.pixelSize: Theme.fontS
                font.features: { "tnum": 1 }
                color: Theme.textSecondary
            }
        }
    }
}
