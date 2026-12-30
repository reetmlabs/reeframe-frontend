// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The status bar's Jobs item and its popup: shown while this session has
// exports, the list with each export's state, and Clear finished.
TestCase {
    id: testCase
    name: "JobsPopup"
    width: 1300
    height: 860
    visible: true
    when: windowShown

    property string siteId: ""

    App { id: app; anchors.fill: parent }

    function initTestCase() {
        siteId = SiteManager.addSite("Jobs Site " + Date.now())
        SiteManager.addNode(siteId, ScenarioBackend.url)
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(siteId)
        const client = SiteManager.clientForSite(siteId)
        client.signIn("admin", "e2e-password")
        tryCompare(client, "permissionsKnown", true, 5000)
    }

    function cleanupTestCase() {
        Jobs.clearFinished()
        Jobs.popupOpen = false
        SiteManager.removeSite(siteId)
        CameraModel.clearTestCameras()
    }

    function test_1_hiddenWithoutExports() {
        compare(Jobs.count, 0)
        verify(!findChild(app, "statusExport").visible)
    }

    function test_2_anExportShowsItsProgressAndResult() {
        const now = Date.now()
        Jobs.add("cam-yard", "Back Yard", now - 50 * 60000, now - 40 * 60000)
        const item = findChild(app, "statusExport")
        tryVerify(() => item.visible)
        compare(item.text, "1 export running")
        tryVerify(() => item.width > 60)
        waitForRendering(item)
        mouseClick(item)
        verify(Jobs.popupOpen)
        tryVerify(() => Jobs.data(Jobs.index(0, 0), Qt.UserRole + 3) === "done", 8000)
        compare(item.text, "1 export saved")
        compare(StatusInfo.exportCommand, "jobs.open")
    }

    function test_3_clearFinishedEmptiesTheListAndCloses() {
        const popup = findChild(app, "jobsPopup")
        tryCompare(popup, "opened", true)
        const clear = findChild(popup.contentItem, "jobsClearFinished")
        verify(clear.enabled)
        mouseClick(clear)
        compare(Jobs.count, 0)
        verify(!Jobs.popupOpen)
        tryVerify(() => !findChild(app, "statusExport").visible)
    }
}
