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
    property bool inspectorWas: false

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
        inspectorWas = Shell.inspectorVisible
        Shell.inspectorVisible = true
    }

    function cleanupTestCase() {
        Cameras.status = "all"
        Cameras.query = ""
        Shell.inspectorVisible = inspectorWas
        Shell.currentArea = "live"
        SiteManager.removeSite(siteId)
        // The scenario's cameras would crowd the Live tests that follow.
        CameraModel.clearTestCameras()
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

    function test_5_addFoundCamerasWithALogin() {
        keyClick(Qt.Key_N, Qt.ControlModifier)
        const dialog = findChild(app, "cameraAddDialog")
        tryCompare(dialog, "visible", true)
        tryCompare(findChild(app, "cameraFoundText"), "text", "3 cameras found", 5000)
        // The camera already added is shown but can't be ticked.
        // Rows inside a popup are found from their list.
        const list = findChild(app, "cameraFoundList")
        tryVerify(() => findChild(list, "foundCamera_10.0.0.21") !== null)
        const existing = findChild(list, "foundCamera_10.0.0.21")
        verify(existing.Accessible.description.indexOf("Already added as") === 0)
        compare(existing.enabled, false)
        const confirm = findChild(app, "cameraAddConfirm")
        compare(confirm.text, "Add 2 cameras")
        // No login: the camera that needs one is refused and stays ticked.
        mouseClick(confirm)
        tryCompare(CameraModel, "count", 3, 5000)
        const dome = findChild(list, "foundCamera_10.0.0.31")
        tryVerify(() => dome.Accessible.description.indexOf("refused") >= 0, 5000)
        verify(findChild(app, "cameraAddError").visible)
        compare(confirm.text, "Add 1 camera")
        const user = findChild(app, "cameraAddUsername").field
        user.forceActiveFocus()
        for (const ch of "admin") keyClick(ch)
        const pass = findChild(app, "cameraAddPassword").field
        pass.forceActiveFocus()
        for (const ch of "cam-pass") keyClick(ch)
        mouseClick(confirm)
        tryCompare(dialog, "visible", false, 5000)
        tryCompare(CameraModel, "count", 4, 5000)
    }

    function test_6_addOneByHand() {
        Cameras.addDialogOpen = true
        const dialog = findChild(app, "cameraAddDialog")
        tryCompare(dialog, "visible", true)
        mouseClick(findChild(findChild(app, "cameraAddMode"), "segment_1"))
        const confirm = findChild(app, "cameraAddConfirm")
        compare(confirm.enabled, false)
        const name = findChild(app, "cameraManualName").field
        name.forceActiveFocus()
        for (const ch of "Gate") keyClick(ch)
        const url = findChild(app, "cameraManualUrl").field
        url.forceActiveFocus()
        for (const ch of "http://x") keyClick(ch)
        verify(findChild(app, "cameraManualUrl").errorText.length > 0)
        url.selectAll()
        for (const ch of "rtsp://10.0.0.40/main") keyClick(ch)
        tryCompare(confirm, "enabled", true)
        mouseClick(confirm)
        tryCompare(dialog, "visible", false, 5000)
        tryCompare(CameraModel, "count", 5, 5000)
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

    function test_7_deleteRemovesTheAddedCameras() {
        // The three added in tests 5 and 6, so other test files see the
        // scenario's two cameras again.
        const ids = CameraModel.searchableEntries().map(e => e.id)
                                                   .filter(id => id !== "cam-front" && id !== "cam-yard")
        compare(ids.length, 3)
        for (const id of ids)
            CameraModel.deleteCamera(id)
        tryCompare(CameraModel, "count", 2, 5000)
    }
}
