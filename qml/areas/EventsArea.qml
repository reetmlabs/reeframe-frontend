// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtMultimedia

import "../ui"

// Events: the inbox in the side panel, the selected event's video in the
// work area, the filter and the event's details in the inspector. The list,
// filters, polling and every decision are Events (C++).
AreaLayout {
    id: root

    toolbar: Component {
        Row {
            spacing: Theme.spaceXs
            ToolbarButton {
                objectName: "eventsPause"
                iconName: Events.paused ? "player-play" : "player-pause"
                text: Events.paused ? qsTr("Resume updates") : qsTr("Pause updates")
                showText: true
                checked: Events.paused
                onClicked: Events.paused = !Events.paused
            }
            ToolbarButton {
                objectName: "eventsMarkAllSeen"
                iconName: "checks"
                text: qsTr("Mark all seen")
                showText: true
                enabled: Events.canMarkAllSeen
                onClicked: Events.markAllSeen()
            }
            ToolbarButton {
                objectName: "eventsFilter"
                iconName: "filter"
                text: qsTr("Filter")
                showText: true
                checked: Shell.inspectorVisible
                onClicked: Shell.inspectorVisible = !Shell.inspectorVisible
            }
        }
    }

    side: Component {
        Item {
            UiSegmentedControl {
                id: viewSwitch
                objectName: "eventsView"
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.spaceS }
                accessibleName: qsTr("Show")
                options: [qsTr("Needs attention (%1)").arg(Events.attentionText), qsTr("All")]
                currentIndex: Events.view
                onActivated: (i) => Events.view = i
            }
            Flow {
                id: chipRow
                anchors { left: parent.left; right: parent.right; top: viewSwitch.bottom; margins: Theme.spaceS }
                spacing: Theme.spaceXs
                Repeater {
                    model: Events.chips
                    UiChip {
                        required property var modelData
                        objectName: "eventsChip_" + modelData.kind
                        text: modelData.text
                        removable: modelData.removable
                        onRemoved: Events.clearFilter(modelData.kind)
                    }
                }
            }
            ListView {
                id: list
                objectName: "eventsList"
                anchors { left: parent.left; right: parent.right; top: chipRow.bottom; bottom: parent.bottom; topMargin: Theme.spaceS }
                clip: true
                model: Events.events
                currentIndex: Events.selectedRow
                keyNavigationEnabled: false
                activeFocusOnTab: true
                boundsBehavior: Flickable.StopAtBounds
                Accessible.role: Accessible.List
                Accessible.name: qsTr("Events")
                ScrollBar.vertical: ScrollBar {}
                Keys.onUpPressed: Events.selectPrevious()
                Keys.onDownPressed: Events.selectNext()
                onAtYEndChanged: if (atYEnd && Events.hasMore) Events.loadMore()

                Text {
                    objectName: "eventsEmpty"
                    anchors.centerIn: parent
                    width: parent.width - Theme.spaceXl * 2
                    visible: text.length > 0
                    text: Events.emptyText
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    font.pixelSize: Theme.fontS
                    color: Theme.textSecondary
                }

                delegate: AbstractButton {
                    id: row
                    required property int index
                    required property string eventId
                    required property string title
                    required property string iconName
                    required property string source
                    required property string timeText
                    required property bool seen
                    required property string seenText
                    required property string tone
                    required property bool selected
                    objectName: "event_" + eventId
                    width: list.width
                    height: Theme.rowHeight * 1.6
                    focusPolicy: Qt.NoFocus
                    hoverEnabled: true
                    Accessible.role: Accessible.ListItem
                    Accessible.name: row.title + ", " + row.source + ", " + row.timeText
                    Accessible.description: row.seenText
                    Accessible.selected: row.selected
                    onClicked: {
                        list.forceActiveFocus()
                        Events.select(row.index)
                    }
                    background: Rectangle {
                        color: row.selected ? Theme.bgSelected : row.hovered ? Theme.bgHover : "transparent"
                        border.color: Theme.focus
                        border.width: row.selected && list.activeFocus ? 1 : 0
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                    }
                    contentItem: Item {
                        TblIcon {
                            id: typeIcon
                            anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                            source: "qrc:/tb/" + row.iconName + ".svg"
                            size: Theme.iconM
                            color: row.tone === "danger" ? Theme.danger : row.tone === "warning" ? Theme.warning
                                 : row.seen ? Theme.textSecondary : Theme.accent
                        }
                        Column {
                            anchors { left: typeIcon.right; leftMargin: Theme.spaceS; right: state.left; rightMargin: Theme.spaceS
                                      verticalCenter: parent.verticalCenter }
                            Text {
                                width: parent.width
                                text: row.title
                                elide: Text.ElideRight
                                font.pixelSize: Theme.fontS
                                font.weight: row.seen ? Font.Normal : Font.DemiBold
                                color: Theme.textPrimary
                            }
                            Text {
                                width: parent.width
                                text: row.source + "  " + row.timeText
                                elide: Text.ElideRight
                                font.pixelSize: Theme.fontXs
                                color: Theme.textSecondary
                            }
                        }
                        Rectangle {
                            id: state
                            anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                            width: stateText.implicitWidth + Theme.spaceS
                            height: stateText.implicitHeight + 4
                            radius: Theme.radiusS
                            color: row.seen ? "transparent" : Theme.dangerSoft
                            Text {
                                id: stateText
                                anchors.centerIn: parent
                                text: row.seen ? qsTr("Seen") : row.seenText
                                font.pixelSize: Theme.fontXs
                                color: row.seen ? Theme.textTertiary : Theme.danger
                            }
                        }
                    }
                }
            }
        }
    }

    inspector: Component {
        EventsInspector {}
    }

    // The selected event.
    Item {
        anchors.fill: parent

        Text {
            anchors.centerIn: parent
            visible: !Events.hasSelection
            text: qsTr("Select an event to play it.")
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
        }

        Item {
            id: header
            visible: Events.hasSelection
            anchors { left: parent.left; right: parent.right; top: parent.top }
            height: Theme.controlHeight + Theme.spaceM
            TblIcon {
                id: headerIcon
                anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                source: Events.selectedIcon.length > 0 ? "qrc:/tb/" + Events.selectedIcon + ".svg" : ""
                size: Theme.iconM
                color: Events.selectedTone === "danger" ? Theme.danger : Events.selectedTone === "warning" ? Theme.warning : Theme.accent
            }
            Text {
                objectName: "eventTitle"
                anchors { left: headerIcon.right; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                text: Events.selectedTitle + "  ·  " + Events.selectedSource
                font.pixelSize: Theme.fontM
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Text {
                anchors { left: parent.left; leftMargin: Theme.spaceM + Theme.iconM + Theme.spaceS + 360 * Theme.scale; verticalCenter: parent.verticalCenter }
                text: Events.selectedTime
                font.pixelSize: Theme.fontS
                color: Theme.textSecondary
            }
            Row {
                anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                spacing: Theme.spaceXs
                UiButton { objectName: "eventReplay"; variant: "ghost"; iconName: "rewind-backward-30"; toolTip: qsTr("Play from the start"); enabled: Events.playCameraId.length > 0; onClicked: Events.replay() }
                UiButton { objectName: "eventPrevious"; variant: "ghost"; iconName: "chevron-up"; toolTip: qsTr("Newer event"); onClicked: Events.selectPrevious() }
                UiButton { objectName: "eventNext"; variant: "ghost"; iconName: "chevron-down"; toolTip: qsTr("Older event"); onClicked: Events.selectNext() }
            }
        }

        Rectangle {
            id: videoFrame
            visible: Events.hasSelection
            anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; margins: Theme.spaceS }
            color: "black"
            radius: Theme.radiusS

            VideoOutput {
                id: video
                anchors.fill: parent
                visible: Events.playCameraId.length > 0
            }
            RecordingPlayback {
                id: playback
                cameraId: Events.playCameraId
                videoSink: video.videoSink
                active: Events.playCameraId.length > 0 && root.visible
                instant: Events.playInstant
                playing: true
                rate: 1
            }
            Text {
                objectName: "eventVideoState"
                anchors.centerIn: parent
                width: parent.width - Theme.spaceXl * 2
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                visible: text.length > 0
                text: Events.playCameraId.length === 0 ? qsTr("This event is about no camera, so there is no video.")
                    : playback.state === "gap" ? qsTr("No recording at the time of this event.")
                    : playback.state === "error" ? qsTr("The recording could not be played.")
                    : playback.state === "resolving" ? qsTr("Loading the recording")
                    : ""
                font.pixelSize: Theme.fontS
                color: "#d0d4da"
            }
        }
    }
}
