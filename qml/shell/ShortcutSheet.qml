// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "../ui"

// Every keyboard shortcut, grouped as the command registry groups them. The
// groups that work where the user is now come first; the rest are dimmed.
Popup {
    id: root

    property var sheet: []

    modal: true
    focus: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(parent ? parent.width - Theme.spaceXl * 2 : 900, 900 * Theme.scale)
    height: Math.min(parent ? parent.height - Theme.spaceXl * 2 : 640, 640 * Theme.scale)
    padding: 0

    onAboutToShow: {
        sheet = CommandRegistry.shortcutSheet()
        Shell.modalOpen = true
    }
    onClosed: Shell.modalOpen = false

    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.45) }

    background: Rectangle {
        color: Theme.bgRaised
        radius: Theme.radiusL
        border.color: Theme.border
    }

    contentItem: ColumnLayout {
        spacing: 0
        Accessible.role: Accessible.Dialog
        Accessible.name: qsTr("Keyboard shortcuts")

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.spaceL
            Text {
                Layout.fillWidth: true
                text: qsTr("Keyboard shortcuts")
                font.pixelSize: Theme.fontL
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }
            ToolbarButton {
                objectName: "shortcutSheetClose"
                iconName: "x"
                text: qsTr("Close")
                onClicked: root.close()
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }

        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: flow.implicitHeight + Theme.spaceL * 2
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            Flow {
                id: flow
                x: Theme.spaceL
                y: Theme.spaceL
                width: flick.width - Theme.spaceL * 2
                spacing: Theme.spaceL

                Repeater {
                    model: root.sheet.filter(g => g.active).concat(root.sheet.filter(g => !g.active))

                    delegate: Column {
                        id: group
                        required property var modelData
                        width: (flow.width - flow.spacing) / 2
                        spacing: 2
                        opacity: group.modelData.active ? 1 : 0.6
                        Accessible.role: Accessible.Grouping
                        Accessible.name: group.modelData.title

                        Text {
                            text: group.modelData.title
                            font.pixelSize: Theme.fontXs
                            font.weight: Font.DemiBold
                            font.capitalization: Font.AllUppercase
                            font.letterSpacing: 0.6
                            color: Theme.textTertiary
                            bottomPadding: Theme.spaceXs
                        }

                        Repeater {
                            model: group.modelData.rows
                            delegate: RowLayout {
                                id: line
                                required property var modelData
                                width: group.width
                                height: Theme.rowHeight
                                Accessible.role: Accessible.StaticText
                                Accessible.name: line.modelData.text

                                Text {
                                    Layout.fillWidth: true
                                    text: line.modelData.text
                                    font.pixelSize: Theme.fontM
                                    color: Theme.textPrimary
                                    elide: Text.ElideRight
                                }
                                Repeater {
                                    model: line.modelData.keys
                                    delegate: Row {
                                        id: choice
                                        required property var modelData
                                        required property int index
                                        spacing: 3
                                        Text {
                                            visible: choice.index > 0
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: qsTr("or")
                                            font.pixelSize: Theme.fontXs
                                            color: Theme.textTertiary
                                            rightPadding: 3
                                        }
                                        Repeater {
                                            model: choice.modelData
                                            delegate: Keycap { required property string modelData; text: modelData }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
