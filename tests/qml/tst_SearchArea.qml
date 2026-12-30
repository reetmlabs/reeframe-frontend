// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The Search area against the fake backend: a lane per ticked camera with
// its recordings and events, the preview camera, marking a clip with the
// mouse and the I and O keys, and exporting it to the exports folder.
TestCase {
    id: testCase
    name: "SearchArea"
    width: 1400
    height: 900
    visible: true
    when: windowShown

    property string siteId: ""
    property bool inspectorWas: false

    App { id: app; anchors.fill: parent }

    function initTestCase() {
        siteId = SiteManager.addSite("Search Site " + Date.now())
        SiteManager.addNode(siteId, ScenarioBackend.url)
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(siteId)
        const client = SiteManager.clientForSite(siteId)
        client.signIn("admin", "e2e-password")
        tryCompare(client, "permissionsKnown", true, 5000)
        CameraModel.refresh()
        tryCompare(CameraModel, "count", 2, 5000)
        Shell.currentArea = "search"
        // The inspector is kept per area: open this area's, not Live's.
        inspectorWas = Shell.inspectorVisible
        Shell.inspectorVisible = true
        // The scenario's recordings are up to 3 hours old.
        Search.choosePreset("last7d")
    }

    function cleanupTestCase() {
        Jobs.clearFinished()
        Search.choosePreset("last1h")
        Shell.inspectorVisible = inspectorWas
        Shell.currentArea = "live"
        SiteManager.removeSite(siteId)
        CameraModel.clearTestCameras()
    }

    function lane(id) { return findChild(app, "lane_" + id) }

    function test_1_aLanePerCameraWithRecordingsAndEvents() {
        tryVerify(() => lane("cam-yard") !== null && lane("cam-front") !== null, 5000)
        tryVerify(() => lane("cam-yard").spans.length === 3, 5000)
        verify(lane("cam-yard").markers.length > 0)
        compare(Search.camerasText, "2 of 2")
    }

    function test_2_clickingALanePreviewsItsCamera() {
        const mouse = findChild(app, "laneMouse")
        const yard = lane("cam-yard")
        const y = mouse.mapFromItem(yard, 0, yard.height / 2).y
        mouseClick(mouse, mouse.width * 0.999, y)
        compare(Search.previewCameraId, "cam-yard")
        verify(yard.preview)
        verify(Search.previewInstant.length > 0)
    }

    function test_3_iAndOMarkTheClipAtTheCursor() {
        Search.clearMarks()
        Search.seekAt(0.99, 1)
        keyClick(Qt.Key_I)
        verify(Search.hasIn)
        Search.seekAt(0.999, 1)
        keyClick(Qt.Key_O)
        verify(Search.hasOut)
        verify(Search.inFraction < Search.outFraction)
    }

    function test_4_exportSavesOneFilePerCamera() {
        const mouse = findChild(app, "laneMouse")
        // The last 50 minutes: only Back Yard records then.
        mouseDrag(mouse, mouse.width * 0.995, 10, mouse.width * 0.004, 0)
        verify(Search.hasIn && Search.hasOut)
        compare(Search.clipCameras.length, 1)
        compare(Search.clipCameras[0].name, "Back Yard")
        verify(Search.canExport, Search.exportReason)
        mouseClick(findChild(app, "searchExportButton"))
        tryCompare(Jobs, "count", 1, 3000)
        tryVerify(() => Jobs.data(Jobs.index(0, 0), 259) === "done", 8000)
        verify(Jobs.data(Jobs.index(0, 0), 258).indexOf("Saved as Back Yard") === 0)
    }

    function test_5_untickingACameraRemovesItsLane() {
        const index = Search.cameras.indexOfId("cam-front")
        Search.cameras.toggle(index)
        tryVerify(() => lane("cam-front") === null, 5000)
        compare(Search.camerasText, "1 of 2")
        Search.cameras.toggle(index)
        tryVerify(() => lane("cam-front") !== null, 5000)
    }
}
