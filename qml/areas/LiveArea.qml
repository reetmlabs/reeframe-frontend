// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQml
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window

import "../ui"

// Live: the camera list on the left, the matrix with the timeline below it,
// and the selected camera's recordings on the right. An enlarged camera
// opens over the matrix, which keeps playing underneath.
AreaLayout {
    id: root

    readonly property alias stack: stack
    readonly property CameraPanel cameraPanel: root.sideItem as CameraPanel
    readonly property RecordingsPanel recordingsPanel: root.inspectorItem as RecordingsPanel

    // An enlarged camera; its recordings open in the inspector.
    Component {
        id: fullCameraView
        FullCameraView {
            onViewRecordingsRequested: (camId, camName) => {
                if (root.recordingsPanel)
                    root.recordingsPanel.showCamera(camId, camName)
                Shell.inspectorVisible = true
            }
        }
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
                stack.push(fullCameraView, {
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

    /* The matrix in the main window comes here; each matrix of the profile
       has its window (MatrixWindow), whose matrix view moves here while it
       doesn't float. */
    Item {
        id: liveHost
        objectName: "liveHost"
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: timelineBar.top }
    }

    StackView {
        id: stack
        objectName: "overlayStack"
        anchors.fill: liveHost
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

    // While every matrix floats, Live says where they went.
    Column {
        visible: Matrices.note.length > 0
        anchors.centerIn: liveHost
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
            text: Matrices.note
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
            onClicked: Matrices.mainMatrix.dock()
        }
    }

    /* Drives TimelineController, which every tile in every window and the
       enlarged view read to choose live video or a recording. It stays in
       the main window. Ctrl+T collapses it to a strip. */
    TimelineBar {
        id: timelineBar
        objectName: "timelineBar"
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
    }

    Instantiator {
        model: Matrices
        delegate: MatrixWindow {
            id: matrixWindow
            mainHost: liveHost
            selectedCameraId: root.cameraPanel ? root.cameraPanel.selectedCameraId : ""
            onCameraTileSelected: (cameraId, cameraName) => {
                if (root.cameraPanel)
                    root.cameraPanel.selectCamera(cameraId, cameraName)
            }
            // A floating matrix enlarges into a camera window.
            onRequestFullScreen: (params) => matrixWindow.matrix.floating ? Matrices.openCamera(params)
                                                                          : stack.push(fullCameraView, params)
        }
    }

    Instantiator {
        model: Matrices.cameraWindows
        delegate: CameraWindow {}
    }

    /* New profile, rename, Save as, delete and share. */
    ProfileDialogs {}

    /* Remove matrix, for an extra matrix shown in the main window. */
    RemoveMatrixDialog {
        matrix: Matrices.attached
        visible: Matrices.attached !== null && Matrices.attached.removeAsked
    }

    /* The selected camera, or all cameras when none is. */
    Binding {
        target: Timeline
        property: "selectedCameraIds"
        value: root.cameraPanel && root.cameraPanel.selectedCameraId.length > 0
               ? [root.cameraPanel.selectedCameraId] : []
    }
}
