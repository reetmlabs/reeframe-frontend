// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// Picks one moment: quick picks on the left; the month calendar, the time
// fields with the zone, and Cancel / the action on the right. Enter in the
// calendar or a field applies. Everything it shows comes from its model;
// the model's accepted signal carries the moment.
FocusScope {
    id: root

    required property DateTimePickerModel model
    property string actionText: qsTr("Go to time")

    signal canceled()

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight

    Accessible.role: Accessible.Grouping
    Accessible.name: root.model.valueText

    Row {
        id: row
        spacing: Theme.spaceM

        Column {
            id: picks
            width: Math.round(150 * Theme.scale)
            spacing: 2

            Text {
                text: qsTr("Quick picks")
                color: Theme.textTertiary
                font.pixelSize: Theme.fontXs
                bottomPadding: Theme.spaceXs
            }
            Repeater {
                model: root.model.quickPicks
                UiButton {
                    required property var modelData
                    objectName: "quickPick_" + modelData.id
                    width: picks.width
                    variant: "ghost"
                    leftAligned: true
                    text: modelData.label
                    enabled: modelData.enabled
                    onClicked: root.model.pick(modelData.id)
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

            MonthCalendar {
                id: calendar
                model: root.model
                focus: true
                onActivated: root.model.apply()
            }

            TimeFields {
                model: root.model
                onActivated: root.model.apply()
            }

            Text {
                objectName: "dateTimePickerError"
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
                    objectName: "dateTimePickerCancel"
                    text: qsTr("Cancel")
                    onClicked: root.canceled()
                }
                UiButton {
                    objectName: "dateTimePickerApply"
                    variant: "primary"
                    text: root.actionText
                    enabled: root.model.canApply
                    onClicked: root.model.apply()
                }
            }
        }
    }
}
