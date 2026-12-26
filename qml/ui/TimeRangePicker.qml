// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// Picks a time range: presets on the left; "Custom range" shows From and
// To, each edited with the DateTimePicker's calendar and time fields. The
// model's applied signal carries the range.
FocusScope {
    id: root

    required property TimeRangePickerModel model
    // Which end the calendar edits in a custom range.
    property bool editingEnd: false
    readonly property DateTimePickerModel edited: editingEnd ? model.to : model.from

    signal canceled()

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight

    Accessible.role: Accessible.Grouping
    Accessible.name: qsTr("Time range")
    Accessible.description: root.model.rangeText

    Row {
        id: row
        spacing: Theme.spaceM

        Column {
            id: presets
            width: Math.round(150 * Theme.scale)
            spacing: 2

            Repeater {
                model: root.model.presets
                UiButton {
                    required property var modelData
                    objectName: "rangePreset_" + modelData.id
                    width: presets.width
                    variant: "ghost"
                    leftAligned: true
                    toggle: true
                    checked: root.model.preset === modelData.id
                    focus: checked
                    text: modelData.label
                    onClicked: root.model.choose(modelData.id)
                }
            }
        }

        Rectangle {
            width: 1
            height: main.height
            color: Theme.border
        }

        Column {
            id: main
            spacing: Theme.spaceS

            // From / To, each showing its moment; the calendar edits the checked one.
            Row {
                visible: root.model.custom
                spacing: Theme.spaceXs
                UiButton {
                    objectName: "rangeEditFrom"
                    width: calendar.width / 2 - 2
                    variant: "ghost"
                    toggle: true
                    checked: !root.editingEnd
                    text: qsTr("From %1").arg(root.model.from.shortText)
                    toolTip: root.model.from.valueText
                    onClicked: root.editingEnd = false
                }
                UiButton {
                    objectName: "rangeEditTo"
                    width: calendar.width / 2 - 2
                    variant: "ghost"
                    toggle: true
                    checked: root.editingEnd
                    text: qsTr("To %1").arg(root.model.to.shortText)
                    toolTip: root.model.to.valueText
                    onClicked: root.editingEnd = true
                }
            }

            MonthCalendar {
                id: calendar
                visible: root.model.custom
                model: root.edited
                onActivated: root.model.apply()
            }

            TimeFields {
                visible: root.model.custom
                model: root.edited
                onActivated: root.model.apply()
            }

            Text {
                objectName: "timeRangeText"
                width: calendar.width
                wrapMode: Text.WordWrap
                text: root.model.rangeText
                color: Theme.textSecondary
                font.pixelSize: Theme.fontS
            }

            Text {
                objectName: "timeRangeError"
                visible: text.length > 0
                width: calendar.width
                wrapMode: Text.WordWrap
                text: root.model.error
                color: Theme.danger
                font.pixelSize: Theme.fontXs
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }

            Row {
                anchors.right: parent.right
                spacing: Theme.spaceS
                UiButton {
                    objectName: "timeRangeCancel"
                    text: qsTr("Cancel")
                    onClicked: root.canceled()
                }
                UiButton {
                    objectName: "timeRangeApply"
                    variant: "primary"
                    text: qsTr("Apply")
                    enabled: root.model.canApply
                    onClicked: root.model.apply()
                }
            }
        }
    }
}
