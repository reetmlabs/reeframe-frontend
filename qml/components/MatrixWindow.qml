// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window

import "../ui"

// One matrix of the profile and its own window. Matrices places, shows and
// hides the window. The matrix view stays in the window while the matrix
// floats and moves into the main window (mainHost) while it doesn't; it is
// the same item, so video keeps running. The toolbar has the matrix's grid
// template, Add camera, Save, full screen, dock back and, for an extra
// matrix, Remove matrix. Closing the window parks the matrix: it stays in
// the profile, and its view goes until the Matrices list opens it again.
Window {
    id: win

    required property MatrixEntry matrix
    required property Item mainHost
    property string selectedCameraId: ""

    signal cameraTileSelected(string cameraId, string cameraName)
    signal requestFullScreen(var params)

    objectName: win.matrix.main ? "floatWindow" : "matrixWindow"
    title: win.matrix.title
    width: Math.round(1280 * Theme.scale)
    height: Math.round(760 * Theme.scale)
    minimumWidth: Math.round(480 * Theme.scale)
    minimumHeight: Math.round(320 * Theme.scale)
    color: Theme.bgApp
    Component.onCompleted: win.matrix.attachWindow(win)

    CommandAction { id: gridCommand; commandId: "layout.grid" }

    Rectangle {
        id: bar
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: Theme.controlHeight + Theme.spaceS * 2
        visible: !win.matrix.fullScreen
        color: Theme.bgPanel
        Accessible.role: Accessible.ToolBar
        Accessible.name: qsTr("Floating matrix: %1").arg(win.matrix.name)

        Row {
            anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
            spacing: Theme.spaceS
            Text {
                objectName: "floatName"
                text: win.matrix.name
                font.pixelSize: Theme.fontM
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                anchors.verticalCenter: parent.verticalCenter
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Rectangle {
                objectName: "floatUnsaved"
                visible: win.matrix.dirty
                width: Math.round(8 * Theme.scale)
                height: width
                radius: width / 2
                color: Theme.accent
                anchors.verticalCenter: parent.verticalCenter
                Accessible.role: Accessible.StaticText
                Accessible.name: qsTr("Unsaved changes")
            }
        }

        Row {
            anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
            spacing: Theme.spaceXs
            ToolbarButton {
                id: gridButton
                objectName: "floatGridTemplate"
                command: gridCommand
                showText: true
                text: win.matrix.templateText
                Accessible.name: qsTr("Grid template, %1").arg(win.matrix.templateText)
                Accessible.role: Accessible.ButtonMenu
                TemplateMenu {
                    objectName: "floatTemplateMenu"
                    matrix: win.matrix
                    y: gridButton.height
                }
            }
            UiButton {
                id: addButton
                objectName: "floatAddCamera"
                variant: "ghost"
                iconName: "plus"
                text: qsTr("Add camera")
                Accessible.role: Accessible.ButtonMenu
                onClicked: win.matrix.cameraMenuOpen = true
                UiMenu {
                    objectName: "floatCameraMenu"
                    y: addButton.height
                    visible: win.matrix.cameraMenuOpen
                    onClosed: win.matrix.cameraMenuOpen = false
                    UiMenuItem {
                        visible: win.matrix.cameraChoices.length === 0
                        height: visible ? implicitHeight : 0
                        text: qsTr("Every camera is on this matrix")
                        enabled: false
                    }
                    Repeater {
                        model: win.matrix.cameraChoices
                        UiMenuItem {
                            required property var modelData
                            objectName: "floatCamera_" + modelData.cameraId
                            text: modelData.name
                            iconName: "video"
                            onTriggered: win.matrix.addCamera(modelData.cameraId)
                        }
                    }
                }
            }
            UiButton {
                objectName: "floatSave"
                variant: "ghost"
                iconName: "device-floppy"
                toolTip: qsTr("Save profile")
                enabled: win.matrix.dirty
                onClicked: win.matrix.save()
            }
            UiButton {
                objectName: "floatRemove"
                visible: !win.matrix.main
                variant: "ghost"
                iconName: "trash"
                toolTip: qsTr("Remove matrix")
                onClicked: win.matrix.remove()
            }
            UiButton {
                objectName: "floatFullScreen"
                variant: "ghost"
                iconName: "maximize"
                toolTip: qsTr("Full screen")
                onClicked: win.matrix.fullScreen = true
            }
            UiButton {
                objectName: "floatDockBack"
                variant: "ghost"
                iconName: "app-window"
                toolTip: qsTr("Dock back")
                onClicked: win.matrix.dock()
            }
        }
        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.border }
    }

    Item {
        id: floatHost
        anchors { left: parent.left; right: parent.right; top: bar.visible ? bar.bottom : parent.top; bottom: parent.bottom }
    }

    // Gone while the matrix is parked, so its cameras stop streaming.
    Loader {
        active: !win.matrix.parked
        sourceComponent: MatrixView {
            objectName: win.matrix.main ? "matrixView" : "extraMatrixView"
            parent: win.matrix.floating ? floatHost : win.mainHost
            anchors.fill: parent
            layout: win.matrix.layout
            active: win.matrix.active
            showBands: win.matrix.main
            selectedCameraId: win.selectedCameraId
            onCameraTileSelected: (cameraId, cameraName) => win.cameraTileSelected(cameraId, cameraName)
            onRequestFullScreen: (params) => win.requestFullScreen(params)
        }
    }

    RemoveMatrixDialog {
        matrix: win.matrix
        visible: win.matrix.floating && win.matrix.removeAsked
    }

    // Escape leaves full screen.
    Shortcut {
        sequence: "Escape"
        enabled: win.matrix.fullScreen
        onActivated: win.matrix.fullScreen = false
    }
}
