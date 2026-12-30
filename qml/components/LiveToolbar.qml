// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick

// The Live area's toolbar in the top bar: Grid template (G), Edit layout
// (E), Save / Save as with the unsaved dot (Ctrl+S, Ctrl+Shift+S), Float
// (Ctrl+Shift+D) with Window options, the Matrices list, the timeline
// (Ctrl+T) and Full screen (F11).
Row {
    id: root

    spacing: Theme.spaceXs / 2

    CommandAction { id: gridCommand; commandId: "layout.grid" }
    CommandAction { id: editCommand; commandId: "layout.edit" }
    CommandAction { id: saveCommand; commandId: "layout.save" }
    CommandAction { id: floatCommand; commandId: "matrix.float" }
    CommandAction { id: timelineCommand; commandId: "view.timeline" }
    CommandAction { id: fullScreenCommand; commandId: "view.fullScreen" }

    ToolbarButton {
        id: gridButton
        objectName: "liveGridTemplate"
        command: gridCommand
        showText: true
        text: LiveLayout.templateText
        Accessible.name: qsTr("Grid template, %1").arg(LiveLayout.templateText)
        Accessible.role: Accessible.ButtonMenu

        TemplateMenu {
            id: templateMenu
            objectName: "liveTemplateMenu"
            y: gridButton.height
        }
    }

    ToolbarButton {
        objectName: "liveEditLayout"
        command: editCommand
    }

    UiSplitButton {
        objectName: "liveSave"
        command: saveCommand
        showDot: LiveLayout.dirty
        menuName: qsTr("Save options")
        menu: UiMenu {
            CommandMenuItem { commandId: "layout.save" }
            CommandMenuItem { commandId: "layout.saveAs" }
            UiMenuItem {
                text: qsTr("Revert to saved")
                iconName: "arrow-back-up"
                enabled: LiveLayout.dirty
                disabledReason: qsTr("No unsaved changes")
                onTriggered: LiveLayout.revert()
            }
        }
    }

    UiSplitButton {
        objectName: "liveFloat"
        command: floatCommand
        menuName: qsTr("Window options")
        menu: UiMenu {
            CommandMenuItem { commandId: "matrix.float" }
            CommandMenuItem { commandId: "matrix.new" }
            CommandMenuItem { commandId: "matrix.remove" }
        }
    }

    // Every matrix of the profile and where it is; a closed one opens again.
    UiButton {
        id: matricesButton
        objectName: "liveMatrices"
        variant: "ghost"
        iconName: "stack-2"
        toolTip: qsTr("Matrices")
        Accessible.name: qsTr("Matrices")
        Accessible.role: Accessible.ButtonMenu
        onClicked: Matrices.listOpen = true
        UiMenu {
            objectName: "matricesMenu"
            y: matricesButton.height
            visible: Matrices.listOpen
            onClosed: Matrices.listOpen = false
            Repeater {
                model: Matrices
                UiMenuItem {
                    required property MatrixEntry matrix
                    objectName: "matrixItem_" + matrix.matrixId
                    text: qsTr("%1 (%2)").arg(matrix.name).arg(matrix.placeText)
                    iconName: matrix.parked ? "app-window" : "layout-grid"
                    onTriggered: Matrices.openFromList(matrix)
                }
            }
        }
    }

    Rectangle {
        width: 1
        height: Theme.controlHeight - Theme.spaceS
        anchors.verticalCenter: parent.verticalCenter
        color: Theme.border
    }

    ToolbarButton { command: timelineCommand }
    ToolbarButton { command: fullScreenCommand }
}
