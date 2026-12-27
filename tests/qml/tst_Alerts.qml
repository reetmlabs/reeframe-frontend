// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// Events that need attention, whatever area is open: the status bar item,
// the Events badge, an alert toast for a new event and its Play.
TestCase {
    id: testCase
    name: "Alerts"
    width: 1300
    height: 860
    visible: true
    when: windowShown

    property string siteId: ""
    property var typesWere: []

    App { id: app; anchors.fill: parent }

    // The fake server runs on this thread: wait for the answer without
    // blocking it.
    function fake(method, body) {
        const xhr = new XMLHttpRequest()
        xhr.open(method, ScenarioBackend.url + "/__fake/events")
        xhr.setRequestHeader("Content-Type", "application/json")
        xhr.send(body ? JSON.stringify(body) : "")
        tryVerify(() => xhr.readyState === XMLHttpRequest.DONE, 5000)
    }

    function initTestCase() {
        typesWere = AppPrefs.notifyTypes
        AppPrefs.notifyTypes = ["motion", "tamper", "pipeline", "system"]
        Alerts.setIntervalForTest(200)
        siteId = SiteManager.addSite("Alerts Site " + Date.now())
        SiteManager.addNode(siteId, ScenarioBackend.url)
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(siteId)
        const client = SiteManager.clientForSite(siteId)
        client.signIn("admin", "e2e-password")
        tryCompare(client, "permissionsKnown", true, 5000)
        CameraModel.refresh()
        Shell.currentArea = "cameras"
    }

    function cleanupTestCase() {
        fake("DELETE")
        while (Toasts.count > 0)
            Toasts.dismiss(Toasts.data(Toasts.index(0, 0), Qt.UserRole + 1))
        Alerts.setIntervalForTest(10000)
        AppPrefs.notifyTypes = typesWere
        Shell.currentArea = "live"
        SiteManager.removeSite(siteId)
        CameraModel.clearTestCameras()
    }

    function test_1_countShowsInTheStatusBarAndOnTheRail() {
        tryVerify(() => Alerts.count > 0, 10000)
        const item = findChild(app, "statusAlerts")
        verify(item.visible)
        verify(item.text.indexOf("need") > 0)
        compare(findChild(app, "railButton_events").badge, Alerts.count)
        // Nothing that was already there is announced.
        compare(Toasts.count, 0)
    }

    function test_2_aNewEventShowsAnAlertToast() {
        tryVerify(() => CameraModel.cameraIndexById("cam-front") >= 0, 5000)
        const before = Alerts.count
        fake("POST", { camera_id: "cam-front", event_type: "motion_started" })
        tryCompare(Toasts, "count", 1, 5000)
        compare(Toasts.data(Toasts.index(0, 0), Qt.UserRole + 2), "alert")
        compare(Toasts.data(Toasts.index(0, 0), Qt.UserRole + 3), "Motion on Front Door")
        tryCompare(Alerts, "count", before + 1, 5000)
    }

    function test_3_playOpensTheEventInEvents() {
        Toasts.activate(Toasts.data(Toasts.index(0, 0), Qt.UserRole + 1))
        compare(Shell.currentArea, "events")
        compare(Events.selectedTitle, "Motion")
        verify(Events.playInstant.length > 0)
    }

    function test_4_typesLeftOutInSettingsStayQuiet() {
        AppPrefs.notifyTypes = ["system"]
        const before = Alerts.count
        fake("POST", { camera_id: "cam-front", event_type: "motion_started" })
        tryCompare(Alerts, "count", before + 1, 5000)
        compare(Toasts.count, 0)
    }

    function test_5_theStatusItemOpensNeedsAttention() {
        Shell.currentArea = "live"
        Events.view = 1
        mouseClick(findChild(app, "statusAlerts"))
        compare(Shell.currentArea, "events")
        compare(Events.view, 0)
    }
}
