// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The floating matrix window: Ctrl+Shift+D moves the matrix and timeline
// (the same items) into their own window, Live says where they went, and
// docking back or closing the window returns them.
TestCase {
    id: testCase
    name: "FloatingMatrix"
    width: 1300
    height: 860
    visible: true
    when: windowShown

    property string siteId: ""

    App { id: app; anchors.fill: parent }

    function initTestCase() {
        siteId = SiteManager.addSite("Float Site " + Date.now())
        SiteManager.addNode(siteId, ScenarioBackend.url)
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(siteId)
        const client = SiteManager.clientForSite(siteId)
        client.signIn("admin", "e2e-password")
        tryCompare(client, "permissionsKnown", true, 5000)
        Shell.currentArea = "live"
        tryVerify(() => LiveLayout.hasProfile, 5000)
    }

    function cleanupTestCase() {
        LiveLayout.floating = false
        SiteManager.removeSite(siteId)
        CameraModel.clearTestCameras()
    }

    function cleanup() {
        LiveLayout.floating = false
    }

    function test_1_floatMovesTheSameMatrixIntoItsWindow() {
        const matrix = findChild(app, "matrixView")
        const window = findChild(app, "floatWindow")
        verify(matrix.Window.window !== window)
        verify(CommandRegistry.isEnabled("matrix.float"))
        CommandRegistry.trigger("matrix.float")
        verify(LiveLayout.floating)
        verify(CommandRegistry.isChecked("matrix.float"))
        tryVerify(() => window.visible)
        // The very same item, so video doesn't restart.
        compare(findChild(app, "matrixView"), matrix)
        compare(matrix.Window.window, window)
        verify(findChild(app, "floatingNote").visible)
        verify(window.title.indexOf("Reeframe") > 0)
    }

    function test_2_dockBackReturnsIt() {
        const matrix = findChild(app, "matrixView")
        LiveLayout.floating = true
        mouseClick(findChild(app, "dockBack"))
        verify(!LiveLayout.floating)
        tryVerify(() => !findChild(app, "floatWindow").visible)
        verify(matrix.Window.window !== findChild(app, "floatWindow"))
        verify(!findChild(app, "floatingNote").visible)
    }

    function test_3_closingTheWindowDocks() {
        LiveLayout.floating = true
        const window = findChild(app, "floatWindow")
        tryVerify(() => window.visible)
        window.close()
        verify(!LiveLayout.floating)
    }

    function test_4_fullScreenOnlyWhileFloating() {
        LiveLayout.floatFullScreen = true
        verify(!LiveLayout.floatFullScreen)
        LiveLayout.floating = true
        LiveLayout.floatFullScreen = true
        verify(LiveLayout.floatFullScreen)
        LiveLayout.floating = false
        verify(!LiveLayout.floatFullScreen)
    }
}
