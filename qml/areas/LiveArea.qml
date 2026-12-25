// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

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
        Row {
            spacing: Theme.spaceXs / 2
            CommandAction { id: timelineCommand; commandId: "view.timeline" }
            CommandAction { id: fullScreenCommand; commandId: "view.fullScreen" }
            ToolbarButton { command: timelineCommand }
            ToolbarButton { command: fullScreenCommand }
        }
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

    MixedGridBand {
        objectName: "mixedGridBand"
        anchors { left: matrixView.left; right: matrixView.right; top: matrixView.top }
        z: 1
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

    /* The selected camera, or all cameras when none is. */
    Binding {
        target: Timeline
        property: "selectedCameraIds"
        value: root.cameraPanel && root.cameraPanel.selectedCameraId.length > 0
               ? [root.cameraPanel.selectedCameraId] : []
    }
}
