// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window

import "../ui"

// Live: the camera list on the left, the matrix with the timeline below it,
// and the selected camera's recordings on the right. An enlarged camera
// opens over the matrix, which keeps playing underneath.
AreaLayout {
    id: root

    readonly property alias matrixView: matrixView
    readonly property alias stack: stack
    readonly property CameraPanel cameraPanel: root.sideItem as CameraPanel
    readonly property RecordingsPanel recordingsPanel: root.inspectorItem as RecordingsPanel

    function openFullCameraView(params) {
        const view = stack.push(Qt.resolvedUrl("../views/FullCameraView.qml"), params)
        view.viewRecordingsRequested.connect(function(camId, camName) {
            if (root.recordingsPanel)
                root.recordingsPanel.showCamera(camId, camName)
            Shell.inspectorVisible = true
        })
        return view
    }

    workColor: Theme.bgApp

    toolbar: Component {
        LiveToolbar {}
    }

    side: Component {
        CameraPanel {
            objectName: "cameraPanel"
        }
    }

    inspector: Component {
        RecordingsPanel {
            objectName: "recordingsPanel"
            syncedCameraId: root.cameraPanel ? root.cameraPanel.selectedCameraId : ""
            syncedCameraName: root.cameraPanel ? root.cameraPanel.selectedCameraName : ""
            onMaximizeCameraRequested: (camId, camName) => {
                const cam = CameraModel.cameraById(camId)
                root.openFullCameraView({
                    cameraId: camId,
                    cameraName: camName,
                    subRestreamUrl: cam.cameraSubRestreamUrl || "",
                    mainRestreamUrl: cam.cameraMainRestreamUrl || "",
                    isRecording: cam.cameraRecording || false,
                    hasSubStream: (cam.cameraSubRtspUrl || "").length > 0
                })
            }
        }
    }

    /* The matrix, the enlarged camera over it and the timeline. They move
       together into the floating window (LiveLayout.floating) and back;
       the items are never destroyed, so video keeps running. */
    Item {
        id: matrixBlock
        parent: LiveLayout.floating ? floatHost : liveHost
        anchors.fill: parent

        /* MatrixView is never destroyed, so video keeps running. */
        MatrixView {
            id: matrixView
            objectName: "matrixView"
            anchors { left: parent.left; right: parent.right; top: parent.top
                      bottom: timelineBar.top }
            selectedCameraId: root.cameraPanel ? root.cameraPanel.selectedCameraId : ""
            onCameraTileSelected: (cameraId, cameraName) => {
                if (root.cameraPanel)
                    root.cameraPanel.selectCamera(cameraId, cameraName)
            }
            onRequestFullScreen: (params) => root.openFullCameraView(params)
        }

        StackView {
            id: stack
            objectName: "overlayStack"
            anchors.fill: matrixView
            visible: depth > 0
            clip: true

            background: Rectangle { color: Theme.bgWork }

            replaceEnter: Transition {
                NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.durationFast; easing.type: Easing.OutCubic }
            }
            replaceExit: Transition {
                NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.durationFast; easing.type: Easing.OutCubic }
            }
        }

        /* Drives TimelineController, which every tile and the enlarged view read
           to choose live video or a recording. Ctrl+T collapses it to a strip. */
        TimelineBar {
            id: timelineBar
            objectName: "timelineBar"
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        }
    }

    Item {
        id: liveHost
        anchors.fill: parent
    }

    // While floating, Live says where the matrix went.
    Column {
        visible: LiveLayout.floating
        anchors.centerIn: parent
        spacing: Theme.spaceM
        TblIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            source: "qrc:/tb/app-window.svg"
            size: Theme.iconL
            color: Theme.textTertiary
        }
        Text {
            objectName: "floatingNote"
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("%1 is in its own window.").arg(LiveLayout.profileName)
            font.pixelSize: Theme.fontM
            color: Theme.textSecondary
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
        UiButton {
            objectName: "dockBack"
            anchors.horizontalCenter: parent.horizontalCenter
            iconName: "app-window"
            text: qsTr("Dock back")
            onClicked: LiveLayout.floating = false
        }
    }

    CommandAction { id: floatGridCommand; commandId: "layout.grid" }

    Window {
        id: floatWindow
        objectName: "floatWindow"
        title: LiveLayout.floatTitle
        width: Math.round(1280 * Theme.scale)
        height: Math.round(760 * Theme.scale)
        minimumWidth: Math.round(480 * Theme.scale)
        minimumHeight: Math.round(320 * Theme.scale)
        color: Theme.bgApp
        visibility: !LiveLayout.floating ? Window.Hidden
                  : LiveLayout.floatFullScreen ? Window.FullScreen : Window.Windowed
        onClosing: LiveLayout.floating = false

        // Slim toolbar: the profile, its grid template, full screen and dock back.
        Rectangle {
            id: floatBar
            anchors { left: parent.left; right: parent.right; top: parent.top }
            height: Theme.controlHeight + Theme.spaceS * 2
            visible: !LiveLayout.floatFullScreen
            color: Theme.bgPanel
            Accessible.role: Accessible.ToolBar
            Accessible.name: qsTr("Floating matrix")
            Text {
                anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                text: LiveLayout.profileName
                font.pixelSize: Theme.fontM
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }
            Row {
                anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                spacing: Theme.spaceXs
                ToolbarButton {
                    id: floatGridButton
                    objectName: "floatGridTemplate"
                    command: floatGridCommand
                    showText: true
                    text: LiveLayout.templateText
                    Accessible.name: qsTr("Grid template, %1").arg(LiveLayout.templateText)
                    Accessible.role: Accessible.ButtonMenu
                    TemplateMenu {
                        objectName: "floatTemplateMenu"
                        floating: true
                        y: floatGridButton.height
                    }
                }
                UiButton {
                    objectName: "floatFullScreen"
                    variant: "ghost"
                    iconName: "maximize"
                    toolTip: qsTr("Full screen")
                    onClicked: LiveLayout.floatFullScreen = true
                }
                UiButton {
                    objectName: "floatDockBack"
                    variant: "ghost"
                    iconName: "app-window"
                    toolTip: qsTr("Dock back")
                    onClicked: LiveLayout.floating = false
                }
            }
            Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.border }
        }

        Item {
            id: floatHost
            anchors { left: parent.left; right: parent.right; top: floatBar.visible ? floatBar.bottom : parent.top; bottom: parent.bottom }
        }

        // Escape leaves full screen.
        Shortcut {
            sequence: "Escape"
            enabled: LiveLayout.floatFullScreen
            onActivated: LiveLayout.floatFullScreen = false
        }
    }

    /* New profile, rename, Save as, delete and share. */
    ProfileDialogs {}

    /* The selected camera, or all cameras when none is. */
    Binding {
        target: Timeline
        property: "selectedCameraIds"
        value: root.cameraPanel && root.cameraPanel.selectedCameraId.length > 0
               ? [root.cameraPanel.selectedCameraId] : []
    }
}
