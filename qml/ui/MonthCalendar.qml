// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// One month of a DateTimePickerModel: arrows turn the month, the grid
// marks today, the selected day and the days with recordings. Arrow keys
// move the day, Page Up and Page Down turn the month, Enter activates.
FocusScope {
    id: root

    required property DateTimePickerModel model
    readonly property int cell: Math.round(30 * Theme.scale)

    signal activated()

    implicitWidth: cell * 7
    implicitHeight: column.implicitHeight
    activeFocusOnTab: true

    Column {
        id: column
        width: parent.width
        spacing: Theme.spaceXs

        Item {
            width: parent.width
            height: Theme.controlHeight

            UiButton {
                objectName: "calendarPreviousMonth"
                anchors.left: parent.left
                variant: "ghost"
                iconName: "chevron-left"
                toolTip: qsTr("Previous month")
                focusPolicy: Qt.NoFocus
                onClicked: root.model.shiftMonth(-1)
            }
            Text {
                objectName: "calendarMonthTitle"
                anchors.centerIn: parent
                text: root.model.monthTitle
                color: Theme.textPrimary
                font.pixelSize: Theme.fontS
                font.weight: Font.DemiBold
            }
            UiButton {
                objectName: "calendarNextMonth"
                anchors.right: parent.right
                variant: "ghost"
                iconName: "chevron-right"
                toolTip: qsTr("Next month")
                focusPolicy: Qt.NoFocus
                enabled: root.model.canNextMonth
                onClicked: root.model.shiftMonth(1)
            }
        }

        Row {
            Repeater {
                model: root.model.weekdays
                Text {
                    required property string modelData
                    width: root.cell
                    horizontalAlignment: Text.AlignHCenter
                    text: modelData
                    color: Theme.textTertiary
                    font.pixelSize: Theme.fontXs
                }
            }
        }

        Grid {
            id: grid
            objectName: "calendarGrid"
            columns: 7
            focus: true

            Accessible.role: Accessible.Table
            Accessible.name: qsTr("Calendar")
            Accessible.description: root.model.selectedDayName
            Accessible.focusable: true

            Keys.onLeftPressed: root.model.moveDay(-1)
            Keys.onRightPressed: root.model.moveDay(1)
            Keys.onUpPressed: root.model.moveDay(-7)
            Keys.onDownPressed: root.model.moveDay(7)
            Keys.onPressed: (event) => {
                if (event.key === Qt.Key_PageUp)
                    root.model.shiftMonth(-1)
                else if (event.key === Qt.Key_PageDown)
                    root.model.shiftMonth(1)
                else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                    root.activated()
                else
                    return
                event.accepted = true
            }

            Repeater {
                model: root.model.days

                AbstractButton {
                    id: day
                    required property string key
                    required property bool inMonth
                    required property bool today
                    required property bool selected
                    required property bool recorded
                    required property string name
                    required property int day
                    required property bool pickable
                    objectName: "calendarDay_" + key
                    width: root.cell
                    height: root.cell
                    enabled: day.pickable
                    focusPolicy: Qt.NoFocus
                    hoverEnabled: true
                    text: day.day

                    Accessible.role: Accessible.Button
                    Accessible.name: name
                    Accessible.selectable: true
                    Accessible.selected: selected

                    onClicked: {
                        root.model.selectDay(key)
                        grid.forceActiveFocus()
                    }
                    onDoubleClicked: root.activated()

                    background: Rectangle {
                        anchors.fill: parent
                        anchors.margins: 1
                        radius: Theme.radiusS
                        color: day.selected ? Theme.accentFill
                             : day.hovered && day.enabled ? Theme.bgHover : "transparent"
                        border.width: day.selected && grid.activeFocus ? 2
                                    : day.today ? 1 : 0
                        border.color: day.selected ? Theme.focus : Theme.borderStrong
                    }

                    contentItem: Item {
                        Text {
                            anchors.centerIn: parent
                            text: day.text
                            font.pixelSize: Theme.fontS
                            font.weight: day.today ? Font.DemiBold : Font.Normal
                            color: day.selected ? Theme.textOnAccent
                                 : !day.enabled ? Theme.textDisabled
                                 : day.inMonth ? Theme.textPrimary : Theme.textTertiary
                        }
                        // Recordings: a dot under the number.
                        Rectangle {
                            visible: day.recorded
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 4
                            width: 4
                            height: 4
                            radius: 2
                            color: day.selected ? Theme.textOnAccent : Theme.ok
                        }
                    }
                }
            }
        }
    }
}
