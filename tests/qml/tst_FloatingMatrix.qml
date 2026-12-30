// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// Floating windows: Ctrl+Shift+D moves the profile's matrix (the same item)
// into its own window while the timeline stays, Live says where it went, and
// docking back or closing the window returns it. A profile can have more
// matrices in windows of their own; closing one parks it until the Matrices
// list opens it, and only Remove matrix takes it away. A
// camera can open in a window. Leaving an unsaved profile asks first.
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
        CameraModel.refresh()
        tryCompare(CameraModel, "count", 2, 5000)
    }

    // The extra matrices, as the rows of Matrices after the first.
    function extra(i) { return Matrices.data(Matrices.index(i, 0), Qt.UserRole + 1) }

    function cleanupTestCase() {
        LiveLayout.floating = false
        SiteManager.removeSite(siteId)
        CameraModel.clearTestCameras()
    }

    function cleanup() {
        LiveLayout.templateMenuOpen = false
        LiveLayout.floating = false
        LiveLayout.revert()
        while (Matrices.rowCount() > 1) {
            const e = extra(1)
            e.remove()
            if (e.removeAsked)
                e.answerRemove(true)
            tryVerify(() => Matrices.rowCount() === 1 || extra(1) !== e)
        }
        for (let i = Matrices.cameraWindows.count - 1; i >= 0; --i)
            Matrices.cameraWindows.close(Matrices.cameraWindows.data(Matrices.cameraWindows.index(i, 0), Qt.UserRole + 1))
        tryCompare(Matrices.cameraWindows, "count", 0)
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

    function test_5_theFloatingToolbarHasTheGridMenu() {
        const before = LiveLayout.templateText
        CommandRegistry.trigger("matrix.float")
        const window = findChild(app, "floatWindow")
        tryVerify(() => window.visible)
        window.requestActivate()
        tryVerify(() => window.active, 3000)
        const button = findChild(window.contentItem, "floatGridTemplate")
        verify(button)
        tryVerify(() => button.width > 0)
        waitForRendering(window.contentItem)
        mouseClick(button)
        // The floating window's own menu, not the main toolbar's.
        const own = Matrices.mainMatrix
        tryVerify(() => own.templateMenuOpen)
        verify(!LiveLayout.templateMenuOpen)
        const other = own.templates.find(t => !t.current)
        own.applyTemplate(other.id)
        own.templateMenuOpen = false
        compare(LiveLayout.templateText, other.label)
        // Docking closes the menu.
        own.templateMenuOpen = true
        LiveLayout.floating = false
        verify(!own.templateMenuOpen)
        const first = LiveLayout.templates.find(t => t.label === before)
        if (first)
            LiveLayout.applyTemplate(first.id)
    }

    function test_6_theTimelineStaysInTheMainWindow() {
        const timeline = findChild(app, "timelineBar")
        const main = timeline.Window.window
        LiveLayout.floating = true
        tryVerify(() => findChild(app, "floatWindow").visible)
        compare(timeline.Window.window, main)
        verify(timeline.visible)
    }

    function test_7_aNewMatrixFloatsAndTakesCameras() {
        verify(CommandRegistry.isEnabled("matrix.new"))
        CommandRegistry.trigger("matrix.new")
        compare(Matrices.rowCount(), 2)
        const window = findChild(app, "matrixWindow")
        tryVerify(() => window && window.visible)
        verify(window.title.indexOf("matrix 2") > 0, window.title)
        const view = findChild(window.contentItem, "extraMatrixView")
        compare(view.Window.window, window)
        compare(view.layout.rowCount(), 4)
        // Add camera puts it on the first empty tile, and the profile is unsaved.
        const entry = extra(1)
        mouseClick(findChild(window.contentItem, "floatAddCamera"))
        tryVerify(() => entry.cameraMenuOpen)
        compare(entry.cameraChoices.length, 2)
        entry.addCamera("cam-front")
        verify(view.layout.hasCameraAssigned("cam-front"))
        verify(entry.dirty)
        verify(LiveLayout.dirty)
        verify(findChild(window.contentItem, "floatUnsaved").visible)
        mouseClick(findChild(window.contentItem, "floatSave"))
        verify(!LiveLayout.dirty)
        // Closing parks it: it stays in the profile, its window and view go.
        window.close()
        compare(Matrices.rowCount(), 2)
        verify(entry.parked)
        tryVerify(() => !window.visible)
        tryVerify(() => findChild(window.contentItem, "extraMatrixView") === null)
        compare(Matrices.windowCount, 0)
        verify(!LiveLayout.dirty)
        // The Matrices list opens it again.
        mouseClick(findChild(app, "liveMatrices"))
        const menu = findChild(app, "matricesMenu")
        tryVerify(() => menu.opened)
        const item = findChild(menu.contentItem, "matrixItem_" + entry.matrixId)
        verify(item.text.indexOf("Closed") > 0, item.text)
        mouseClick(item)
        verify(!entry.parked)
        tryVerify(() => window.visible)
        tryVerify(() => findChild(window.contentItem, "extraMatrixView") !== null)
        verify(findChild(window.contentItem, "extraMatrixView").layout.hasCameraAssigned("cam-front"))
    }

    function test_8_removeMatrixAsksWhileItHasCameras() {
        CommandRegistry.trigger("matrix.new")
        const window = findChild(app, "matrixWindow")
        tryVerify(() => window && window.visible)
        const entry = extra(1)
        entry.addCamera("cam-back")
        mouseClick(findChild(window.contentItem, "floatRemove"))
        verify(entry.removeAsked)
        const dialog = findChild(window.contentItem, "removeMatrixDialog")
        tryVerify(() => dialog.opened)
        mouseClick(findChild(dialog.contentItem, "removeMatrixConfirm"))
        tryCompare(Matrices, "windowCount", 0)
        compare(Matrices.rowCount(), 1)
    }

    function test_9_aCameraOpensInItsOwnWindow() {
        Matrices.openCamera({ cameraId: "cam-front", cameraName: "Front Door", subRestreamUrl: "" })
        tryCompare(Matrices.cameraWindows, "count", 1)
        const window = findChild(app, "cameraWindow")
        tryVerify(() => window && window.visible)
        compare(window.title, "Front Door · Reeframe")
        compare(Matrices.windowCount, 1)
        mouseClick(findChild(window.contentItem, "cameraWindowClose"))
        tryCompare(Matrices.cameraWindows, "count", 0)
    }

    function test_10_atMostFourWindows() {
        for (let i = 0; i < 3; ++i)
            CommandRegistry.trigger("matrix.new")
        LiveLayout.floating = true
        compare(Matrices.windowCount, 4)
        verify(!Matrices.canOpenWindow)
        verify(!CommandRegistry.isEnabled("matrix.new"))
        Matrices.openCamera({ cameraId: "cam-front", cameraName: "Front Door" })
        compare(Matrices.cameraWindows.count, 0)
    }

    function test_11_removeMatrixInTheMainWindow() {
        CommandRegistry.trigger("matrix.new")
        const entry = extra(1)
        entry.addCamera("cam-back")
        entry.dock()
        compare(Matrices.attached, entry)
        // The swapped matrix's window may take the focus; act from the main window.
        testCase.Window.window.requestActivate()
        tryVerify(() => CommandRegistry.isEnabled("matrix.remove"))
        CommandRegistry.trigger("matrix.remove")
        verify(entry.removeAsked)
        const dialog = findChild(app, "removeMatrixDialog")
        tryVerify(() => dialog.opened)
        compare(dialog.matrix, entry)
        mouseClick(findChild(dialog.contentItem, "removeMatrixConfirm"))
        tryVerify(() => Matrices.rowCount() === 1)
        // The profile's own matrix stays in its window until docked.
        verify(LiveLayout.floating)
        verify(!CommandRegistry.isEnabled("matrix.remove"))
    }

    function test_12_leavingAnUnsavedProfileAsks() {
        const first = TileLayoutModel.activeProfileId
        const view = findChild(app, "matrixView")
        view.layout.assignCamera(view.layout.addTile(), "cam-front")
        verify(LiveLayout.dirty)
        verify(LiveLayout.createProfile("Float other " + Date.now()))
        verify(Matrices.leaveAsked)
        compare(TileLayoutModel.activeProfileId, first)
        const dialog = findChild(app, "leaveProfileDialog")
        tryVerify(() => dialog.opened)
        mouseClick(findChild(dialog.contentItem, "leaveDiscard"))
        verify(!Matrices.leaveAsked)
        verify(TileLayoutModel.activeProfileId !== first)
        verify(!LiveLayout.dirty)
        LiveLayout.load(first)
        compare(TileLayoutModel.activeProfileId, first)
    }

    function test_13_switchingSitesWithUnsavedChangesAsks() {
        const other = SiteManager.addSite("Float other site " + Date.now())
        const here = SiteManager.activeSiteIndex
        const view = findChild(app, "matrixView")
        view.layout.assignCamera(view.layout.addTile(), "cam-front")
        SiteManager.requestActiveSite(SiteManager.siteIndexById(other))
        verify(Matrices.leaveAsked)
        verify(Matrices.leaveQuestion.indexOf("Float other site") > 0, Matrices.leaveQuestion)
        compare(SiteManager.activeSiteIndex, here)
        Matrices.answerLeave("cancel")
        compare(SiteManager.activeSiteIndex, here)
        verify(LiveLayout.dirty)
        SiteManager.requestActiveSite(SiteManager.siteIndexById(other))
        Matrices.answerLeave("discard")
        compare(SiteManager.activeSiteIndex, SiteManager.siteIndexById(other))
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(siteId)
        SiteManager.removeSite(other)
        tryVerify(() => LiveLayout.hasProfile, 5000)
        verify(!LiveLayout.dirty)
    }
}
