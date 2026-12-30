// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The toast stack: at most three, newest last, actions, alerts with Play
// and Dismiss, and nothing leaves while the pointer is on the stack.
TestCase {
    id: testCase
    name: "ToastStack"
    width: 1200
    height: 800
    visible: true
    when: windowShown

    App { id: app; anchors.fill: parent }

    SignalSpy { id: actionSpy; target: Toasts; signalName: "actionTriggered" }
    SignalSpy { id: playSpy; target: Toasts; signalName: "playRequested" }

    function idAt(row) { return Toasts.data(Toasts.index(row, 0), Qt.UserRole + 1) }
    function titleAt(row) { return Toasts.data(Toasts.index(row, 0), Qt.UserRole + 3) }

    // Toasts from earlier test files may still be up.
    function init() { cleanup() }

    function cleanup() {
        Toasts.held = false
        while (Toasts.count > 0)
            Toasts.dismiss(idAt(0))
        actionSpy.clear()
        playSpy.clear()
    }

    function test_keepsTheNewestThree() {
        for (const m of ["one", "two", "three", "four"])
            Toasts.show(m)
        compare(Toasts.count, 3)
        compare(titleAt(0), "two")
        compare(titleAt(2), "four")
        // The same message again doesn't stack.
        Toasts.show("four")
        compare(Toasts.count, 3)
    }

    function test_actionRunsOnceAndCloses() {
        Toasts.showWithAction("Camera deleted", "Undo", ["cam-1"], 5000)
        const stack = findChild(app, "toastStack")
        const toast = findChild(stack, "toast_" + idAt(0))
        verify(toast)
        tryVerify(() => toast.width > 0)
        waitForRendering(stack)
        const button = findChild(toast, "toastAction")
        mouseClick(button)
        compare(actionSpy.count, 1)
        compare(actionSpy.signalArguments[0][0][0], "cam-1")
        compare(Toasts.count, 0)
    }

    function test_alertPlaysWithItsPayload() {
        Toasts.showAlert("Motion on Front door", "12:04", { eventId: "ev-1" })
        compare(Toasts.data(Toasts.index(0, 0), Qt.UserRole + 2), "alert")
        Toasts.activate(idAt(0))
        compare(playSpy.count, 1)
        compare(playSpy.signalArguments[0][0].eventId, "ev-1")
        compare(actionSpy.count, 0)
    }

    function test_leavesAfterItsTimeUnlessHeld() {
        Toasts.showWithAction("Short", "", null, 1000)
        Toasts.held = true
        wait(1400)
        compare(Toasts.count, 1)
        Toasts.held = false
        // Two more seconds once the pointer leaves.
        tryCompare(Toasts, "count", 0, 3500)
    }
}
