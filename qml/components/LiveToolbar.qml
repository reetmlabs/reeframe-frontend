// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// The Live area's toolbar in the top bar: Grid template (G), Edit layout
// (E), Save / Save as with the unsaved dot (Ctrl+S, Ctrl+Shift+S), Float
// (Ctrl+Shift+D), the timeline (Ctrl+T) and Full screen (F11).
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

        UiMenu {
            id: templateMenu
            objectName: "liveTemplateMenu"
            y: gridButton.height
            visible: LiveLayout.templateMenuOpen
            onClosed: LiveLayout.templateMenuOpen = false

            Repeater {
                model: LiveLayout.templates
                UiMenuItem {
                    required property var modelData
                    objectName: "template_" + modelData.id
                    text: modelData.label
                    checkable: true
                    checked: modelData.current
                    onTriggered: LiveLayout.applyTemplate(modelData.id)
                }
            }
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

    ToolbarButton {
        objectName: "liveFloat"
        command: floatCommand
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
