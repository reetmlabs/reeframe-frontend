// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The Cameras area against the fake backend: the table and the status
// counts, filtering, editing a camera in the inspector, and the delete
// confirmation.
TestCase {
    id: testCase
    name: "CamerasArea"
    width: 1400
    height: 900
    visible: true
    when: windowShown

    property string siteId: ""

    App { id: app; anchors.fill: parent }

    function initTestCase() {
        siteId = SiteManager.addSite("Cameras Site " + Date.now())
        SiteManager.addNode(siteId, ScenarioBackend.url)
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(siteId)
        const client = SiteManager.clientForSite(siteId)
        client.signIn("admin", "e2e-password")
        tryCompare(client, "permissionsKnown", true, 5000)
        CameraModel.refresh()
        tryCompare(CameraModel, "count", 2, 5000)
        Shell.currentArea = "cameras"
        Shell.inspectorVisible = true
    }

    function cleanupTestCase() {
        Cameras.status = "all"
        Cameras.query = ""
        Shell.currentArea = "live"
        SiteManager.removeSite(siteId)
    }

    function table() { return findChild(findChild(app, "cameraTable"), "tableView") }

    function test_1_countsAndFilters() {
        tryCompare(table(), "rows", 2, 5000)
        compare(Cameras.sections[0].count, 2)
        compare(Cameras.sections[1].count, 1)
        mouseClick(findChild(app, "cameraStatus_recording"))
        tryCompare(table(), "rows", 1)
        Cameras.status = "all"
        Cameras.query = "yard"
        tryCompare(table(), "rows", 1)
        Cameras.query = "nothing like it"
        tryCompare(table(), "rows", 0)
        compare(findChild(app, "tableEmpty").visible, true)
        Cameras.query = ""
        tryCompare(table(), "rows", 2)
    }

    function test_2_editAndSave() {
        tryVerify(() => table().itemAtCell(0, 1) !== null)
        mouseClick(table().itemAtCell(0, 1))
        tryCompare(Cameras, "selectionCount", 1)
        const title = findChild(app, "cameraInspectorTitle")
        tryVerify(() => title.text.length > 0)
        const oldName = title.text
        const save = findChild(app, "cameraSave")
        compare(save.enabled, false)
        const field = findChild(app, "cameraName").field
        field.forceActiveFocus()
        field.selectAll()
        keyClick(Qt.Key_Delete)
        compare(save.enabled, false, "an empty name can't be saved")
        for (const ch of "Renamed camera") keyClick(ch)
        tryCompare(save, "enabled", true)
        mouseClick(save)
        tryCompare(title, "text", "Renamed camera", 5000)
        verify(CameraModel.cameraIndexById(Cameras.currentId) >= 0)
        // Back to how it was, for the other tests.
        field.forceActiveFocus()
        field.selectAll()
        for (const ch of oldName) keyClick(ch)
        mouseClick(save)
        tryCompare(title, "text", oldName, 5000)
    }

    function test_3_ctrlFFocusesTheFilter() {
        keyClick(Qt.Key_F, Qt.ControlModifier)
        tryVerify(() => findChild(app, "cameraFilter").activeFocus)
    }

    function test_4_deleteAsksFirst() {
        mouseClick(findChild(app, "cameraDelete"))
        const dialog = findChild(app, "cameraDeleteDialog")
        tryCompare(dialog, "visible", true)
        verify(Cameras.deleteQuestion.indexOf("Delete ") === 0)
        keyClick(Qt.Key_Escape)
        tryCompare(Cameras, "deleteDialogOpen", false)
        compare(CameraModel.count, 2)
    }
}
