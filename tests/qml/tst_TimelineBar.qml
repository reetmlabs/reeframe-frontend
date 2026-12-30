// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The timeline bar draws what the Timeline view model computes and forwards
// clicks to it; the logic itself is covered by tst_TimelineViewModel.
TestCase {
    id: testCase
    name: "TimelineBar"
    width: 1280
    height: 800
    visible: true
    when: windowShown

    TimelineBar {
        id: bar
        width: 1000
        anchors.bottom: parent.bottom
    }

    function init() {
        Shell.timelineVisible = true
        TimelineController.goLive()
        tryCompare(bar, "height", Theme.timelineHeight)
    }

    function test_heightFollowsCtrlT() {
        Shell.timelineVisible = false
        tryCompare(bar, "height", Theme.timelineCollapsedHeight)
        verify(!findChild(bar, "timelinePreviousEvent").visible)
        verify(findChild(bar, "timelinePlayPause").visible)
        verify(findChild(bar, "timelineLive").visible)
    }

    function test_controlsHaveAccessibleNames() {
        for (const name of ["timelinePreviousEvent", "timelineFrameBack", "timelinePlayPause",
                            "timelineFrameForward", "timelineNextEvent", "timelineSpeed",
                            "timelineJump", "timelineLive"]) {
            const item = findChild(bar, name)
            verify(item !== null, name)
            verify(item.Accessible.name.length > 0, name)
        }
        compare(findChild(bar, "timelineScale").Accessible.role, Accessible.Slider)
        compare(findChild(bar, "timelineSubText").text, Timeline.subText)
    }

    function test_scaleWidthReachesTheViewModel() {
        const scale = findChild(bar, "timelineScale")
        tryCompare(Timeline, "scaleWidth", scale.width)
        verify(Timeline.ticks.length > 0)
    }

    function test_playPauseAndLive() {
        const play = findChild(bar, "timelinePlayPause")
        mouseClick(play)
        compare(TimelineController.isLive, false)
        compare(TimelineController.isPlaying, false)
        compare(play.text, "Play")
        mouseClick(play)
        compare(TimelineController.isPlaying, true)
        compare(play.text, "Pause")
        mouseClick(findChild(bar, "timelineLive"))
        compare(TimelineController.isLive, true)
    }

    function test_clickOnTheScaleSeeksAndWheelZooms() {
        const scale = findChild(bar, "timelineScale")
        const before = Timeline.rangeText
        mouseWheel(scale, scale.width / 2, scale.height / 2, 0, 120)
        verify(Timeline.rangeText !== before)
        mouseClick(scale, scale.width * 0.2, scale.height / 2)
        compare(TimelineController.isLive, false)
        verify(findChild(bar, "timelinePlayhead").visible)
    }

    function test_jumpToTime() {
        Timeline.requestJump()
        const popup = findChild(bar, "timelineJumpPopup")
        tryCompare(popup, "opened", true)
        const picker = Timeline.jumpPicker
        // A time still to come can't be applied.
        picker.value = picker.latest + 60 * 1000
        verify(!picker.canApply)
        verify(popup.opened)
        // An hour back, then Enter in the calendar jumps there.
        // The popup's items are searched from the picker.
        const pickerItem = findChild(bar, "timelineJumpPicker")
        mouseClick(findChild(pickerItem, "quickPick_hourAgo"))
        const grid = findChild(pickerItem, "calendarGrid")
        grid.forceActiveFocus()
        keyClick(Qt.Key_Return)
        tryCompare(popup, "opened", false)
        compare(TimelineController.isLive, false)
    }

    function test_cancelClosesTheJump() {
        Timeline.requestJump()
        const popup = findChild(bar, "timelineJumpPopup")
        tryCompare(popup, "opened", true)
        mouseClick(findChild(bar, "dateTimePickerCancel"))
        tryCompare(popup, "opened", false)
        compare(Timeline.jumpOpen, false)
    }
}
