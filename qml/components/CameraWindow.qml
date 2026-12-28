// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Window

import "../ui"

// One camera in a window of its own, from a tile's "Open in new window" or a
// floating matrix's enlarge. It follows the timeline like the tiles. It is
// not saved and does not reopen.
Window {
    id: win

    required property int windowId
    required property string cameraId
    required property string cameraName
    required property string restreamUrl
    required property bool cameraRecording
    required property string windowTitle

    objectName: "cameraWindow"
    title: win.windowTitle
    width: Math.round(960 * Theme.scale)
    height: Math.round(540 * Theme.scale) + bar.height
    minimumWidth: Math.round(320 * Theme.scale)
    minimumHeight: Math.round(200 * Theme.scale)
    color: Theme.bgApp
    visible: true
    onClosing: Matrices.cameraWindows.close(win.windowId)

    Rectangle {
        id: bar
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: Theme.controlHeight + Theme.spaceS * 2
        visible: win.visibility !== Window.FullScreen
        color: Theme.bgPanel
        Accessible.role: Accessible.ToolBar
        Accessible.name: qsTr("Camera window")
        Text {
            anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
            text: win.cameraName
            font.pixelSize: Theme.fontM
            font.weight: Font.DemiBold
            color: Theme.textPrimary
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        Row {
            anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
            spacing: Theme.spaceXs
            UiButton {
                objectName: "cameraWindowFullScreen"
                variant: "ghost"
                iconName: "maximize"
                toolTip: qsTr("Full screen")
                onClicked: win.showFullScreen()
            }
            UiButton {
                objectName: "cameraWindowClose"
                variant: "ghost"
                iconName: "x"
                toolTip: qsTr("Close")
                onClicked: Matrices.cameraWindows.close(win.windowId)
            }
        }
        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.border }
    }

    CameraTile {
        objectName: "cameraWindowTile"
        anchors { left: parent.left; right: parent.right; top: bar.visible ? bar.bottom : parent.top; bottom: parent.bottom }
        cameraId: win.cameraId
        cameraName: win.cameraName
        restreamUrl: win.restreamUrl
        isRecording: win.cameraRecording
    }

    // Escape leaves full screen.
    Shortcut {
        sequence: "Escape"
        enabled: win.visibility === Window.FullScreen
        onActivated: win.showNormal()
    }
}
