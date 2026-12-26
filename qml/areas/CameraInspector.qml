// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// The selected camera's settings in sections, with Save and Cancel at the
// bottom. The edit copy, validation and saving are CameraForm (C++).
Item {
    id: root

    CameraForm {
        id: form
        cameraId: Cameras.currentId
        onSaved: Toasts.show(qsTr("Camera saved."))
    }

    FocusOnSignal { source: Cameras; signal: "inspectorFocusRequested"; target: nameField.field }

    component SectionTitle: Text {
        font.pixelSize: Theme.fontXs
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.6
        color: Theme.textSecondary
        topPadding: Theme.spaceM
        Accessible.role: Accessible.Heading
    }

    Text {
        anchors.centerIn: parent
        width: parent.width - Theme.spaceXl * 2
        visible: !form.hasCamera
        text: Cameras.selectionCount > 1 ? qsTr("%1 cameras selected. Use the toolbar to enable, disable or delete them.").arg(Cameras.selectionCount)
                                         : qsTr("Select a camera to see its settings.")
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontS
        color: Theme.textSecondary
    }

    Flickable {
        id: scroller
        visible: form.hasCamera
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: footer.top }
        contentHeight: column.implicitHeight + Theme.spaceL
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        Column {
            id: column
            x: Theme.spaceM
            width: scroller.width - Theme.spaceM * 2
            spacing: Theme.spaceS
            enabled: Cameras.canWrite

            Row {
                topPadding: Theme.spaceM
                spacing: Theme.spaceS
                TblIcon { source: "qrc:/tb/video.svg"; size: Theme.iconM; color: Theme.textPrimary; anchors.verticalCenter: parent.verticalCenter }
                Text {
                    objectName: "cameraInspectorTitle"
                    text: form.title
                    font.pixelSize: Theme.fontL
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
            }
            Text {
                visible: text.length > 0
                width: parent.width
                text: form.subtitle
                font.pixelSize: Theme.fontS
                color: Theme.textSecondary
                elide: Text.ElideRight
            }
            UiBanner {
                objectName: "cameraNote"
                width: parent.width
                kind: "warning"
                closable: false
                text: form.recordingNote
            }
            UiBanner {
                width: parent.width
                kind: "info"
                closable: false
                text: Cameras.canWrite ? "" : Cameras.writeReason
            }

            SectionTitle { text: qsTr("General") }
            UiTextField {
                id: nameField
                objectName: "cameraName"
                width: parent.width
                label: qsTr("Name")
                text: form.name
                errorText: form.nameError
                onEdited: (t) => form.name = t
            }
            UiTextField {
                objectName: "cameraLocation"
                width: parent.width
                label: qsTr("Location")
                placeholderText: qsTr("e.g. Ground floor, reception")
                text: form.location
                onEdited: (t) => form.location = t
            }
            UiSwitch {
                objectName: "cameraEnabled"
                width: parent.width
                text: qsTr("Enabled")
                checked: form.enabled
                onToggled: form.enabled = checked
            }

            SectionTitle { text: qsTr("Streams") }
            UiTextField {
                objectName: "cameraRtsp"
                width: parent.width
                label: qsTr("Main stream")
                text: form.rtspUrl
                errorText: form.rtspError
                onEdited: (t) => form.rtspUrl = t
            }
            UiTextField {
                objectName: "cameraSubRtsp"
                width: parent.width
                label: qsTr("Sub stream (optional)")
                text: form.subRtspUrl
                errorText: form.subRtspError
                onEdited: (t) => form.subRtspUrl = t
            }
            UiTextField {
                objectName: "cameraUsername"
                width: parent.width
                label: qsTr("Username")
                text: form.username
                onEdited: (t) => form.username = t
            }
            UiTextField {
                objectName: "cameraPassword"
                width: parent.width
                label: qsTr("Password")
                secret: true
                placeholderText: qsTr("Unchanged")
                text: form.password
                onEdited: (t) => form.password = t
            }
            Text { text: qsTr("Live view uses"); font.pixelSize: Theme.fontS; color: Theme.textSecondary }
            UiSegmentedControl {
                objectName: "cameraLiveStream"
                accessibleName: qsTr("Live view uses")
                options: [qsTr("Sub stream"), qsTr("Main stream")]
                currentIndex: form.liveStreamIndex
                onActivated: (i) => form.liveStreamIndex = i
            }

            SectionTitle { text: qsTr("Recording and retention") }
            UiSegmentedControl {
                objectName: "cameraRecording"
                accessibleName: qsTr("Recording")
                options: [qsTr("Record"), qsTr("Off")]
                currentIndex: form.recordingIndex
                onActivated: (i) => form.recordingIndex = i
            }
            Text { text: qsTr("Keep recordings"); font.pixelSize: Theme.fontS; color: Theme.textSecondary }
            UiSegmentedControl {
                objectName: "cameraRetentionMode"
                accessibleName: qsTr("Keep recordings")
                options: [qsTr("Server default"), qsTr("Own number of days")]
                currentIndex: form.retentionIndex
                onActivated: (i) => form.retentionIndex = i
            }
            Row {
                visible: form.retentionIndex === 1
                spacing: Theme.spaceS
                UiSpinBox {
                    objectName: "cameraRetentionDays"
                    from: 1
                    to: 3650
                    value: form.retentionDays
                    Accessible.name: qsTr("Days to keep recordings")
                    onValueModified: form.retentionDays = value
                }
                Text { text: qsTr("days"); font.pixelSize: Theme.fontS; color: Theme.textSecondary; anchors.verticalCenter: parent.verticalCenter }
            }

            SectionTitle { text: qsTr("Motion") }
            UiSwitch {
                objectName: "cameraMotion"
                width: parent.width
                text: qsTr("Detect motion")
                checked: form.motionEnabled
                onToggled: form.motionEnabled = checked
            }
            UiSegmentedControl {
                objectName: "cameraMotionMode"
                visible: form.motionEnabled
                accessibleName: qsTr("Motion detection looks at")
                options: [qsTr("Key frames"), qsTr("Every frame")]
                currentIndex: form.motionModeIndex
                onActivated: (i) => form.motionModeIndex = i
            }
            Text {
                visible: form.motionEnabled
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("Key frames use far less processor time; every frame catches short movements.")
                font.pixelSize: Theme.fontXs
                color: Theme.textTertiary
            }
        }
    }

    Rectangle {
        id: footer
        visible: form.hasCamera
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: visible ? Theme.controlHeight + Theme.spaceM * 2 + (errorLine.visible ? errorLine.height : 0) : 0
        color: Theme.bgPanel
        Rectangle { width: parent.width; height: 1; color: Theme.border }
        Text {
            id: errorLine
            objectName: "cameraSaveError"
            visible: form.errorText.length > 0
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.spaceM }
            text: form.errorText
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontXs
            color: Theme.danger
        }
        Row {
            anchors { right: parent.right; rightMargin: Theme.spaceM; bottom: parent.bottom; bottomMargin: Theme.spaceM }
            spacing: Theme.spaceS
            UiButton {
                objectName: "cameraCancel"
                text: qsTr("Cancel")
                enabled: form.dirty
                onClicked: form.revert()
            }
            UiButton {
                objectName: "cameraSave"
                variant: "primary"
                text: form.saving ? qsTr("Saving") : qsTr("Save")
                enabled: form.canSave
                onClicked: form.save()
            }
        }
    }
}
