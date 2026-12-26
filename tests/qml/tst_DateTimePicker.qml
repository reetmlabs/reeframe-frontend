// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The pickers by keyboard and mouse: the calendar moves with the arrows,
// fields take typed digits and arrows, quick picks set the moment, Enter
// applies, and a custom range edits From and To with the same parts.
TestCase {
    id: testCase
    name: "DateTimePicker"
    width: 700
    height: 820
    visible: true
    when: windowShown

    DateTimePickerModel { id: dtModel }
    TimeRangePickerModel { id: rangeModel }

    DateTimePicker {
        id: picker
        model: dtModel
    }

    TimeRangePicker {
        id: rangePicker
        y: 400
        model: rangeModel
    }

    SignalSpy { id: accepted; target: dtModel; signalName: "accepted" }
    SignalSpy { id: applied; target: rangeModel; signalName: "applied" }

    function init() {
        dtModel.latest = Date.now()
        dtModel.reset(Date.now() - 3 * 24 * 3600 * 1000)
        accepted.clear()
        applied.clear()
    }

    function test_arrowsMoveTheDayAndEnterApplies() {
        const grid = findChild(picker, "calendarGrid")
        grid.forceActiveFocus()
        const start = dtModel.selectedKey
        keyClick(Qt.Key_Left)
        verify(dtModel.selectedKey < start)
        keyClick(Qt.Key_Right)
        compare(dtModel.selectedKey, start)
        compare(grid.Accessible.name, "Calendar")
        verify(grid.Accessible.description.length > 0)
        keyClick(Qt.Key_Return)
        compare(accepted.count, 1)
    }

    function test_clickingADaySelectsIt() {
        // The middle of the grid is always in the month shown.
        const day = findChild(picker, "calendarGrid").children[15]
        const key = day.key
        mouseClick(day)
        compare(dtModel.selectedKey, key)
        // The cells update in place.
        compare(findChild(picker, "calendarDay_" + key), day)
        verify(day.Accessible.selected)
    }

    function test_aFutureDayIsDisabled() {
        dtModel.reset(Date.now())
        const today = findChild(picker, "calendarDay_" + dtModel.selectedKey)
        verify(today.enabled)
        if (dtModel.lastKey === dtModel.selectedKey)
            skip("the grid ends today")
        const cells = findChild(picker, "calendarGrid").children
        verify(!cells[cells.length - 2].enabled)
    }

    function test_typedAndSteppedFields() {
        const hour = findChild(picker, "timeFieldHour")
        hour.forceActiveFocus()
        keyClick(Qt.Key_0)
        keyClick(Qt.Key_7)
        compare(dtModel.hour, 7)
        // Two digits move on to the minute.
        const minute = findChild(picker, "timeFieldMinute")
        verify(minute.activeFocus)
        keyClick(Qt.Key_Up)
        keyClick(Qt.Key_Up)
        const expected = (minute.text * 1) % 60
        compare(dtModel.minute, expected)
        // Out of range turns back to the model's value.
        keyClick(Qt.Key_9)
        keyClick(Qt.Key_9)
        compare(minute.text, dtModel.minuteText)
        compare(findChild(picker, "timeFieldZone").text, dtModel.zoneText)
    }

    function test_quickPickNowAndApply() {
        mouseClick(findChild(picker, "quickPick_now"))
        verify(Math.abs(dtModel.value - Date.now()) < 5000)
        const apply = findChild(picker, "dateTimePickerApply")
        verify(apply.enabled)
        mouseClick(apply)
        compare(accepted.count, 1)
    }

    function test_aTimeStillToComeBlocksApply() {
        dtModel.reset(Date.now())
        dtModel.latest = Date.now() - 3600 * 1000
        verify(findChild(picker, "dateTimePickerError").visible)
        verify(!findChild(picker, "dateTimePickerApply").enabled)
    }

    function test_rangePresetsAndCustom() {
        mouseClick(findChild(rangePicker, "rangePreset_today"))
        compare(rangeModel.preset, "today")
        verify(!findChild(rangePicker, "rangeEditFrom").visible)
        mouseClick(findChild(rangePicker, "rangePreset_custom"))
        verify(rangeModel.custom)
        const from = findChild(rangePicker, "rangeEditFrom")
        const to = findChild(rangePicker, "rangeEditTo")
        verify(from.visible && from.checked)
        // Two quick clicks would be one double click.
        wait(Qt.styleHints.mouseDoubleClickInterval + 50)
        mouseClick(to)
        verify(to.checked)
        compare(rangePicker.edited, rangeModel.to)
        mouseClick(findChild(rangePicker, "timeRangeApply"))
        compare(applied.count, 1)
    }
}
