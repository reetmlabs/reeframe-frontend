// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// First run against the fake backend: test and connect to a server, sign
// in, add a camera found on the network, and open a first layout with it.
TestCase {
    id: testCase
    name: "FirstRun"
    width: 1300
    height: 860
    visible: true
    when: windowShown

    App { id: app; anchors.fill: parent }

    function initTestCase() {
        compare(SiteManager.count, 0, "first run needs a computer without sites")
        Shell.currentArea = "live"
        FirstRun.start()
    }

    function cleanupTestCase() {
        if (FirstRun.active)
            FirstRun.skip()
        // The fake server is shared by every test: take the added camera off.
        const added = CameraModel.searchableEntries().map(e => e.id)
                                                     .filter(id => id !== "cam-front" && id !== "cam-yard")
        for (const id of added)
            CameraModel.deleteCamera(id)
        tryCompare(CameraModel, "count", 2, 5000)
        for (let i = SiteManager.count - 1; i >= 0; --i)
            SiteManager.removeSite(SiteManager.activeSiteId)
        CameraModel.clearTestCameras()
    }

    function test_1_showsInLiveWithoutASite() {
        verify(FirstRun.active)
        compare(FirstRun.step, 0)
        verify(findChild(app, "firstRunPage").visible)
        verify(!findChild(app, "loginView").visible)
        verify(!FirstRun.canContinue)
        // The cards keep their text off the border.
        for (const name of ["firstRunServer", "firstRunCoordinator"]) {
            const card = findChild(app, name)
            compare(card.contentItem.x, Theme.spaceL)
            compare(card.contentItem.y, Theme.spaceL)
            compare(card.contentItem.width, card.width - Theme.spaceL * 2)
        }
    }

    function test_2_aWrongAddressSaysSo() {
        FirstRun.serverUrl = "http://127.0.0.1:9"
        FirstRun.test()
        tryCompare(FirstRun, "testTone", "danger", 5000)
        compare(FirstRun.step, 0)
    }

    function test_3_connectingTestsFirstThenSignsIn() {
        FirstRun.serverUrl = ScenarioBackend.url
        verify(FirstRun.canContinue)
        mouseClick(findChild(app, "firstRunContinue"))
        tryCompare(FirstRun, "step", 1, 5000)
        verify(FirstRun.testText.indexOf("Reeframe 0.4.0-e2e found") === 0)
        compare(SiteManager.count, 1)
        // The full-screen sign-in stays hidden: first run asks.
        verify(!findChild(app, "loginView").visible)
        FirstRun.signIn("admin", "wrong")
        tryVerify(() => FirstRun.errorText.length > 0, 5000)
        verify(!FirstRun.needsSetupToken, "a server with users needs no token")
        FirstRun.signIn("admin", "e2e-password")
        tryCompare(FirstRun, "step", 2, 5000)
    }

    function test_3b_aFreshServerAsksForItsSetupToken() {
        // Back to Account on a server that was just installed.
        const site = SiteManager.activeSiteId
        SiteManager.clientForSite(site).logout()
        tryVerify(() => !SiteManager.clientForSite(site).hasSession, 5000)
        FirstRun.back()
        compare(FirstRun.step, 1)
        ScenarioBackend.setFreshInstall("setup-7f3a")
        const tokenField = findChild(app, "firstRunSetupToken")
        verify(!tokenField.visible)
        FirstRun.signIn("admin", "e2e-password")
        tryCompare(FirstRun, "needsSetupToken", true, 5000)
        verify(tokenField.visible)
        FirstRun.signIn("admin", "e2e-password", "wrong")
        tryVerify(() => FirstRun.errorText.indexOf("setup token") >= 0, 5000)
        compare(FirstRun.step, 1)
        // The same user as before, so the shared server stays as it was.
        FirstRun.signIn("admin", "e2e-password", "setup-7f3a")
        tryCompare(FirstRun, "step", 2, 5000)
        verify(!FirstRun.needsSetupToken)
    }

    function test_4_addingAFoundCamera() {
        tryVerify(() => FirstRun.discovery.rowCount() === 3, 5000)
        // New devices start ticked. Dome 4MP needs a login: untick it,
        // Bullet 8MP stays.
        let dome = -1
        for (let i = 0; i < FirstRun.discovery.rowCount(); ++i)
            if (FirstRun.discovery.data(FirstRun.discovery.index(i, 0), Qt.UserRole + 2) === "10.0.0.31")
                dome = i
        verify(dome >= 0)
        FirstRun.discovery.toggle(dome)
        compare(FirstRun.continueText, "Add 1 camera")
        FirstRun.next()
        tryCompare(FirstRun, "step", 3, 5000)
        verify(FirstRun.doneText.indexOf("1 camera added") === 0)
    }

    function test_5_openLiveBuildsTheFirstLayout() {
        tryVerify(() => CameraModel.count >= 1, 5000)
        FirstRun.next()
        verify(!FirstRun.active)
        compare(Shell.currentArea, "live")
        verify(TileLayoutModel.rowCount() >= 1)
        verify(!findChild(app, "firstRunPage").visible)
    }
}
