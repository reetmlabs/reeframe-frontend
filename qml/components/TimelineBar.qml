// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// The timeline under the Live matrix: transport, the time and what it
// drives, the scale with recording coverage, event markers and the
// playhead, and LIVE. 72 px, or 28 px collapsed (Ctrl+T). Everything it
// shows comes from the Timeline view model.
Rectangle {
    id: root

    readonly property bool expanded: Shell.timelineVisible

    implicitHeight: root.expanded ? Theme.timelineHeight : Theme.timelineCollapsedHeight
    color: Theme.bgPanel
    clip: true

    Behavior on implicitHeight {
        NumberAnimation { duration: Theme.durationFast; easing.type: Easing.OutCubic }
    }

    Accessible.role: Accessible.ToolBar
    Accessible.name: qsTr("Timeline")

    Rectangle {
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 1
        color: Theme.border
    }

    CommandAction { id: previousEventCommand; commandId: "event.previous" }
    CommandAction { id: frameBackCommand; commandId: "frame.back" }
    CommandAction { id: playCommand; commandId: "playback.toggle" }
    CommandAction { id: frameForwardCommand; commandId: "frame.forward" }
    CommandAction { id: nextEventCommand; commandId: "event.next" }
    CommandAction { id: jumpCommand; commandId: "time.jump" }
    CommandAction { id: liveCommand; commandId: "tile.live" }

    Row {
        id: layout
        anchors { fill: parent; topMargin: 1 }

        // ---------------------------------------------------- transport
        Item {
            id: transport
            width: transportRow.width + Theme.spaceM * 2
            height: parent.height

            Row {
                id: transportRow
                anchors.centerIn: parent
                spacing: 2

                ToolbarButton {
                    objectName: "timelinePreviousEvent"
                    visible: root.expanded
                    command: previousEventCommand
                    enabled: Timeline.hasPreviousEvent
                    implicitHeight: Theme.timelineCollapsedHeight
                }
                ToolbarButton {
                    objectName: "timelineFrameBack"
                    visible: root.expanded
                    command: frameBackCommand
                    enabled: Timeline.canStepFrame
                    implicitHeight: Theme.timelineCollapsedHeight
                }
                ToolbarButton {
                    objectName: "timelinePlayPause"
                    iconName: Timeline.playing ? "player-pause" : "player-play"
                    text: Timeline.playing ? qsTr("Pause") : qsTr("Play")
                    implicitHeight: root.expanded ? Theme.timelineCollapsedHeight : Theme.timelineCollapsedHeight - 4
                    iconSize: Theme.iconM + 2
                    onClicked: Timeline.togglePlay()
                    Accessible.description: playCommand.toolTip
                    background: Rectangle {
                        radius: Theme.radiusS
                        color: Theme.bgHover
                    }
                }
                ToolbarButton {
                    objectName: "timelineFrameForward"
                    visible: root.expanded
                    command: frameForwardCommand
                    enabled: Timeline.canStepFrame
                    implicitHeight: Theme.timelineCollapsedHeight
                }
                ToolbarButton {
                    objectName: "timelineNextEvent"
                    visible: root.expanded
                    command: nextEventCommand
                    enabled: Timeline.hasNextEvent
                    implicitHeight: Theme.timelineCollapsedHeight
                }
                ToolbarButton {
                    id: speedButton
                    objectName: "timelineSpeed"
                    visible: root.expanded
                    showText: true
                    iconSize: 0
                    text: Timeline.speedText
                    implicitHeight: Theme.timelineCollapsedHeight
                    Accessible.name: qsTr("Speed %1").arg(Timeline.speedText)
                    Accessible.description: qsTr("Slower [, faster ]")
                    onClicked: speedMenu.open()

                    Menu {
                        id: speedMenu
                        objectName: "timelineSpeedMenu"
                        y: -height - Theme.spaceXs
                        Repeater {
                            model: Timeline.speeds
                            MenuItem {
                                required property var modelData
                                text: modelData.label
                                checkable: true
                                checked: modelData.current
                                onTriggered: Timeline.setSpeed(modelData.value)
                            }
                        }
                    }
                }
                ToolbarButton {
                    id: jumpButton
                    objectName: "timelineJump"
                    visible: root.expanded
                    command: jumpCommand
                    implicitHeight: Theme.timelineCollapsedHeight
                }
            }
        }

        Rectangle { width: 1; height: parent.height; color: Theme.border; visible: root.expanded }

        // ---------------------------------------------------- time
        Item {
            id: info
            width: root.expanded ? Math.round(150 * Theme.scale) : timeLabel.implicitWidth + Theme.spaceM * 2
            height: parent.height

            Column {
                anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                spacing: 2

                Text {
                    id: timeLabel
                    objectName: "timelineTime"
                    text: Timeline.timeText
                    color: Theme.textPrimary
                    font.pixelSize: root.expanded ? Theme.fontL : Theme.fontS
                    font.weight: Font.DemiBold
                    font.features: { "tnum": 1 }
                    Accessible.role: Accessible.StaticText
                    Accessible.name: Timeline.playheadText
                }
                Text {
                    objectName: "timelineSubText"
                    visible: root.expanded
                    text: Timeline.subText
                    color: Theme.textTertiary
                    font.pixelSize: Theme.fontXs
                }
            }
        }

        Rectangle { width: 1; height: parent.height; color: Theme.border }

        // ---------------------------------------------------- scale
        Item {
            id: scale
            objectName: "timelineScale"
            width: layout.width - transport.width - info.width - right.width - 3
            height: parent.height
            clip: true

            Accessible.role: Accessible.Slider
            Accessible.name: qsTr("Timeline, %1").arg(Timeline.rangeText)
            Accessible.description: Timeline.playheadText
            Accessible.focusable: true

            Binding { target: Timeline; property: "scaleWidth"; value: scale.width; when: scale.width > 0 }

            readonly property real bandY: root.expanded ? Math.round(32 * Theme.scale) : Math.round(10 * Theme.scale)
            readonly property real bandHeight: root.expanded ? Math.round(10 * Theme.scale) : Math.round(6 * Theme.scale)

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                preventStealing: true
                onPressed: (mouse) => Timeline.pressAt(mouse.x)
                onPositionChanged: (mouse) => Timeline.moveTo(mouse.x)
                onReleased: (mouse) => Timeline.releaseAt(mouse.x)
                onWheel: (wheel) => Timeline.zoomAt(wheel.x / scale.width, wheel.angleDelta.y / 120)
            }

            Repeater {
                objectName: "timelineTicks"
                model: root.expanded ? Timeline.ticks : []
                Item {
                    id: tick
                    required property var modelData
                    x: Math.round(modelData.x * scale.width)
                    width: 1
                    height: scale.height

                    Text {
                        visible: tick.modelData.major
                        x: 0
                        y: Math.round(6 * Theme.scale)
                        text: tick.modelData.label
                        color: Theme.textTertiary
                        font.pixelSize: Theme.fontXs - 1
                        font.features: { "tnum": 1 }
                    }
                    Rectangle {
                        y: tick.modelData.major ? Math.round(20 * Theme.scale) : Math.round(23 * Theme.scale)
                        width: 1
                        height: tick.modelData.major ? Math.round(6 * Theme.scale) : Math.round(3 * Theme.scale)
                        color: tick.modelData.major ? Theme.borderStrong : Theme.border
                    }
                }
            }

            Repeater {
                objectName: "timelineCoverage"
                model: Timeline.coverage
                Rectangle {
                    required property var modelData
                    x: modelData.x * scale.width
                    width: Math.max(1, modelData.w * scale.width)
                    y: scale.bandY
                    height: scale.bandHeight
                    radius: 2
                    color: Qt.rgba(Theme.ok.r, Theme.ok.g, Theme.ok.b, 0.35)
                }
            }

            Repeater {
                objectName: "timelineMarkers"
                model: root.expanded ? Timeline.markers : []
                Item {
                    id: marker
                    required property var modelData
                    required property int index
                    objectName: "timelineMarker_" + index
                    // A wider hit area than the 3 px mark.
                    x: Math.round(modelData.x * scale.width) - width / 2
                    y: Math.round(44 * Theme.scale)
                    width: Math.round(11 * Theme.scale)
                    height: Math.round(16 * Theme.scale)

                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.name
                    Accessible.focusable: true
                    Accessible.onPressAction: Timeline.seekToMarker(marker.index)

                    Rectangle {
                        anchors.centerIn: parent
                        width: marker.modelData.count > 1 ? Math.round(5 * Theme.scale) : Math.round(3 * Theme.scale)
                        height: Math.round(12 * Theme.scale)
                        radius: 1
                        color: marker.modelData.color
                    }
                    MouseArea {
                        id: markerMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: Timeline.seekToMarker(marker.index)
                    }
                    UiToolTip {
                        visible: markerMouse.containsMouse
                        text: marker.modelData.name
                    }
                }
            }

            Item {
                id: playhead
                objectName: "timelinePlayhead"
                visible: Timeline.playheadVisible
                x: Math.round(Timeline.playheadX * scale.width)
                height: scale.height

                Rectangle {
                    x: -1
                    width: 2
                    height: parent.height
                    color: Theme.accent
                }
                // The head: a small downward triangle.
                Item {
                    x: -Math.round(5 * Theme.scale)
                    width: Math.round(10 * Theme.scale)
                    height: Math.round(7 * Theme.scale)
                    clip: true
                    visible: root.expanded
                    Rectangle {
                        width: parent.width / Math.SQRT2
                        height: width
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: -height / 2
                        rotation: 45
                        color: Theme.accent
                    }
                }
            }
        }

        Rectangle { width: 1; height: parent.height; color: Theme.border }

        // ---------------------------------------------------- right
        Item {
            id: right
            width: rightRow.width + Theme.spaceM * 2
            height: parent.height

            Row {
                id: rightRow
                anchors.centerIn: parent
                spacing: Theme.spaceS

                Rectangle {
                    objectName: "timelineScope"
                    visible: root.expanded
                    anchors.verticalCenter: parent.verticalCenter
                    height: Math.round(22 * Theme.scale)
                    width: Math.min(chipRow.implicitWidth + Theme.spaceS * 2, Math.round(160 * Theme.scale))
                    radius: height / 2
                    color: Theme.bgHover
                    Accessible.role: Accessible.StaticText
                    Accessible.name: qsTr("Drives %1").arg(Timeline.scopeText)

                    Row {
                        id: chipRow
                        anchors { left: parent.left; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                        spacing: Theme.spaceXs
                        TblIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            source: "qrc:/tb/video.svg"
                            size: Theme.iconS - 2
                            color: Theme.textSecondary
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, Math.round(130 * Theme.scale))
                            elide: Text.ElideRight
                            text: Timeline.scopeText
                            color: Theme.textSecondary
                            font.pixelSize: Theme.fontXs
                        }
                    }
                }

                AbstractButton {
                    id: liveButton
                    objectName: "timelineLive"
                    anchors.verticalCenter: parent.verticalCenter
                    implicitHeight: root.expanded ? Theme.timelineCollapsedHeight : Theme.timelineCollapsedHeight - 6
                    implicitWidth: liveRow.implicitWidth + Theme.spaceM * 2
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    text: qsTr("LIVE")
                    onClicked: Timeline.goLive()

                    Accessible.role: Accessible.Button
                    Accessible.name: Timeline.live ? qsTr("Live, showing live video") : qsTr("Go live")
                    Accessible.description: liveCommand.toolTip

                    background: Rectangle {
                        radius: Theme.radiusS
                        color: liveButton.hovered ? Theme.bgHover : "transparent"
                        border.width: liveButton.visualFocus ? 2 : 1
                        border.color: liveButton.visualFocus ? Theme.focus
                                    : Timeline.live ? Theme.danger : Theme.borderStrong
                    }
                    contentItem: Item {
                        Row {
                            id: liveRow
                            anchors.centerIn: parent
                            spacing: Theme.spaceXs + 2
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 7; height: 7; radius: 3.5
                                color: liveLabel.color
                            }
                            Text {
                                id: liveLabel
                                text: liveButton.text
                                font.pixelSize: Theme.fontS
                                font.weight: Font.DemiBold
                                color: Timeline.live ? Theme.danger : Theme.textSecondary
                            }
                        }
                    }
                    UiToolTip {
                        visible: liveButton.hovered
                        text: liveCommand.toolTip
                    }
                }
            }
        }
    }

    // ---------------------------------------------------- jump to time
    Popup {
        id: jumpPopup
        objectName: "timelineJumpPopup"
        parent: root
        x: Math.min(transport.width - width, Math.max(0, jumpButton.x))
        y: -height - Theme.spaceXs
        padding: Theme.spaceM
        visible: Timeline.jumpOpen
        onClosed: Timeline.jumpOpen = false
        onOpened: jumpField.forceActiveFocus()
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: Theme.bgRaised
            border.color: Theme.border
            radius: Theme.radiusM
        }

        contentItem: Column {
            spacing: Theme.spaceS
            Accessible.role: Accessible.Dialog
            Accessible.name: qsTr("Jump to time")
            Text {
                text: qsTr("Jump to time")
                color: Theme.textPrimary
                font.pixelSize: Theme.fontS
                font.weight: Font.DemiBold
            }
            TextField {
                id: jumpField
                objectName: "timelineJumpField"
                width: Math.round(220 * Theme.scale)
                placeholderText: qsTr("14:05 or 2026-12-18 14:05")
                color: Theme.textPrimary
                placeholderTextColor: Theme.textTertiary
                font.pixelSize: Theme.fontS
                Accessible.name: qsTr("Time")
                onAccepted: if (Timeline.jumpTo(text)) text = ""
                background: Rectangle {
                    color: Theme.bgApp
                    radius: Theme.radiusS
                    border.color: jumpField.activeFocus ? Theme.focus : Theme.border
                }
            }
            Text {
                visible: text.length > 0
                width: jumpField.width
                wrapMode: Text.WordWrap
                text: Timeline.jumpError
                color: Theme.danger
                font.pixelSize: Theme.fontXs
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
        }
    }
}
