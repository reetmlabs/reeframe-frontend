// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// One merged recording session: time range + duration/size, click to preview
// (seeks the global TimelineController, which every live camera tile and
// FullCameraView reacts to), plus an export/download button.
Rectangle {
    id: root

    required property string cameraId
    required property string startTime
    required property string endTime
    required property var sizeBytes
    required property int index

    property string cameraName: ""

    objectName: "recordingSessionRow_" + index
    height: 36
    color: hoverHandler.hovered ? Theme.surfaceHover
         : index % 2 === 0 ? "transparent" : Qt.rgba(1, 1, 1, 0.02)

    function formatTime(iso) {
        return iso ? Qt.formatDateTime(new Date(iso), "hh:mm:ss") : "—"
    }

    function formatDuration(startIso, endIso) {
        if (!endIso)
            return qsTr("recording…")
        const secs = Math.max(0, (new Date(endIso).getTime() - new Date(startIso).getTime()) / 1000)
        if (secs < 60)
            return Math.round(secs) + qsTr("s")
        return Math.floor(secs / 60) + qsTr("m ") + Math.round(secs % 60) + qsTr("s")
    }

    function formatSize(bytes) {
        if (bytes < 0)
            return "—"
        if (bytes < 1024 * 1024)
            return (bytes / 1024).toFixed(0) + " KB"
        return (bytes / (1024 * 1024)).toFixed(1) + " MB"
    }

    Column {
        anchors {
            left: parent.left; leftMargin: Theme.spaceS
            right: exportButton.left; rightMargin: Theme.spaceS
            verticalCenter: parent.verticalCenter
        }

        Text {
            text: root.formatTime(root.startTime) + " – " + root.formatTime(root.endTime)
            font.pixelSize: Theme.fontXs
            color: Theme.textPrimary
            elide: Text.ElideRight
            width: parent.width
        }

        Text {
            text: root.formatDuration(root.startTime, root.endTime) + " · " + root.formatSize(root.sizeBytes)
            font.pixelSize: Theme.fontXs - 1
            color: Theme.textDisabled
            elide: Text.ElideRight
            width: parent.width
        }
    }

    HoverHandler { id: hoverHandler }

    TapHandler {
        // Global: every camera tile (and FullCameraView, if maximized)
        // reacts to this same instant, not just whichever camera this
        // session belongs to.
        onTapped: TimelineController.seekTo(root.startTime)
    }

    /* ----- Export action: the clip goes to the Jobs list ----- */
    TblIcon {
        id: exportButton
        objectName: "recordingSessionRowExportButton_" + root.index
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Export session")
        Accessible.onPressAction: Jobs.addRange(root.cameraId, root.cameraName, root.startTime, root.endTime)
        anchors { right: parent.right; rightMargin: Theme.spaceS + 4; verticalCenter: parent.verticalCenter }
        source: "qrc:/tb/download.svg"
        size: 16
        color: exportMouse.containsMouse ? Theme.textPrimary : Theme.textSecondary

        MouseArea {
            id: exportMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: Jobs.addRange(root.cameraId, root.cameraName, root.startTime, root.endTime)
        }
    }
}
