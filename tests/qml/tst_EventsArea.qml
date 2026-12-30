// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The Events area against the fake backend: the inbox and its count, the
// type filter, the details of a system event with its error, acknowledging,
// and exporting a camera event's clip through Jobs.
TestCase {
    id: testCase
    name: "EventsArea"
    width: 1400
    height: 900
    visible: true
    when: windowShown

    property string siteId: ""
    property bool inspectorWas: false

    App { id: app; anchors.fill: parent }

    function initTestCase() {
        siteId = SiteManager.addSite("Events Site " + Date.now())
        SiteManager.addNode(siteId, ScenarioBackend.url)
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(siteId)
        const client = SiteManager.clientForSite(siteId)
        client.signIn("admin", "e2e-password")
        tryCompare(client, "permissionsKnown", true, 5000)
        CameraModel.refresh()
        tryCompare(CameraModel, "count", 2, 5000)
        // Not "today": the scenario's events are up to 2.5 hours old.
        Events.range = "week"
        Shell.currentArea = "events"
        inspectorWas = Shell.inspectorVisible
        Shell.inspectorVisible = true
    }

    function cleanupTestCase() {
        Jobs.clearFinished()
        Events.resetFilters()
        Events.view = 0
        Shell.inspectorVisible = inspectorWas
        Shell.currentArea = "live"
        SiteManager.removeSite(siteId)
        // The scenario's cameras would crowd the Live tests that follow.
        CameraModel.clearTestCameras()
    }

    function list() { return findChild(app, "eventsList") }

    function test_1_needsAttentionListsTheUnseenNewestFirst() {
        tryCompare(list(), "count", 3, 5000)
        tryCompare(Events, "attentionCount", 3, 5000)
        // The pipeline failure is the newest.
        // 258 is the list's title role.
        compare(Events.events.data(Events.events.index(0, 0), 258), "Pipeline run failed")
        Events.view = 1
        tryVerify(() => list().count > 3, 5000)
        Events.view = 0
        tryCompare(list(), "count", 3, 5000)
    }

    function test_2_typeFilterNarrowsTheList() {
        mouseClick(findChild(app, "eventsType_motion"))
        tryCompare(list(), "count", 2, 5000)
        verify(Events.filtered)
        tryVerify(() => findChild(app, "eventsChip_types") !== null)
        mouseClick(findChild(findChild(app, "eventsChip_types"), "chipRemove"))
        tryCompare(list(), "count", 3, 5000)
    }

    function test_3_systemEventShowsItsError() {
        tryVerify(() => findChild(list(), "event_evt-sys-run") !== null)
        mouseClick(findChild(list(), "event_evt-sys-run"))
        tryCompare(Events, "hasSelection", true)
        compare(Events.playCameraId, "")
        const details = Events.selectedDetails.map(d => d.label + "=" + d.value)
        verify(details.indexOf("Error=Transcoding to H.264 needs OpenH264, which is not installed.") >= 0, details)
        verify(details.indexOf("Source=Night watch") >= 0, details)
        compare(findChild(app, "eventVideoState").text, "This event is about no camera, so there is no video.")
    }

    function test_4_acknowledgeWithANote() {
        verify(Events.canAcknowledge)
        const note = findChild(app, "eventNote")
        note.forceActiveFocus()
        for (const ch of "Known") keyClick(ch)
        mouseClick(findChild(app, "eventAcknowledge"))
        tryCompare(Events, "selectedSeen", true, 5000)
        tryCompare(Events, "attentionCount", 2, 5000)
        const details = Events.selectedDetails.map(d => d.label + "=" + d.value)
        verify(details.indexOf("Note=Known") >= 0, details)
        verify(details.indexOf("State=Acknowledged by admin") >= 0, details)
    }

    function test_5_cameraEventPlaysItsCamera() {
        tryVerify(() => findChild(list(), "event_evt-1") !== null, 5000)
        mouseClick(findChild(list(), "event_evt-1"))
        compare(Events.playCameraId, "cam-front")
        verify(Events.playInstant.length > 0)
        // Down moves to the next, older event.
        list().forceActiveFocus()
        const row = Events.selectedRow
        keyClick(Qt.Key_Up)
        compare(Events.selectedRow, Math.max(0, row - 1))
    }

    function test_6_exportingAClipAddsItToJobs() {
        Jobs.clearFinished()
        const before = Jobs.count
        tryVerify(() => findChild(list(), "event_evt-1") !== null, 5000)
        mouseClick(findChild(list(), "event_evt-1"))
        compare(Events.playCameraId, "cam-front")
        const button = findChild(app, "eventExport")
        tryVerify(() => button.visible && button.width > 0)
        waitForRendering(button)
        mouseClick(button)
        tryCompare(Jobs, "count", before + 1, 3000)
        tryVerify(() => Jobs.data(Jobs.index(Jobs.count - 1, 0), 259) === "done", 8000)
        verify(Jobs.data(Jobs.index(Jobs.count - 1, 0), 258).indexOf("Saved as Front Door") === 0)
        // The status bar's Jobs item opens the Jobs popup.
        compare(StatusInfo.exportCommand, "jobs.open")
    }
}
