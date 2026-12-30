// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// Users and roles against the fake backend: the users table, changing a
// user's role, adding and deleting a user, the role matrix and custom roles
// coming back as pro_required.
TestCase {
    id: testCase
    name: "UsersArea"
    width: 1400
    height: 900
    visible: true
    when: windowShown

    property string siteId: ""
    property bool inspectorWas: false

    App { id: app; anchors.fill: parent }

    function initTestCase() {
        siteId = SiteManager.addSite("Users Site " + Date.now())
        SiteManager.addNode(siteId, ScenarioBackend.url)
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(siteId)
        const client = SiteManager.clientForSite(siteId)
        client.signIn("admin", "e2e-password")
        tryCompare(client, "permissionsKnown", true, 5000)
        Shell.currentArea = "users"
        // The inspector is kept per area: open this area's, not Live's.
        inspectorWas = Shell.inspectorVisible
        Shell.inspectorVisible = true
        Shell.setSection("users", "users")
    }

    function cleanupTestCase() {
        Shell.inspectorVisible = inspectorWas
        Shell.currentArea = "live"
        SiteManager.removeSite(siteId)
        CameraModel.clearTestCameras()
    }

    function rowOf(name) {
        for (let i = 0; i < Users.users.rowCount(); ++i)
            if (Users.users.data(Users.users.index(i, 0), Qt.UserRole + 2) === name)
                return i
        return -1
    }

    function test_1_listsTheSitesUsers() {
        tryVerify(() => Users.users.rowCount() === 3, 5000)
        verify(rowOf("dana") >= 0)
        compare(Users.sections[0].count, 3)
        tryCompare(Users, "matrixColumns", Users.matrixColumns)
        tryVerify(() => Users.matrixColumns.length === 5, 3000)
    }

    function test_2_myOwnRoleCantBeChanged() {
        Users.selectUser(rowOf("admin"))
        tryVerify(() => Users.currentIsMe, 3000)
        verify(!findChild(app, "userRole").enabled)
    }

    function test_3_changingARoleSavesOnlyThatField() {
        Users.selectUser(rowOf("dana"))
        compare(Users.editRole, "operator")
        verify(!Users.dirty)
        Users.editRole = "viewer"
        verify(Users.dirty)
        const save = findChild(app, "userSave")
        tryVerify(() => save.visible && save.width > 0)
        waitForRendering(save)
        mouseClick(save)
        tryVerify(() => Users.users.data(Users.users.index(rowOf("dana"), 0), Qt.UserRole + 3) === "Viewer", 3000)
        verify(!Users.dirty)
        Users.editRole = "operator"
        Users.save()
        tryVerify(() => !Users.dirty, 3000)
    }

    function test_4_addingAndDeletingAUser() {
        keyClick(Qt.Key_N, Qt.ControlModifier)
        tryCompare(Users, "dialog", "add")
        Users.createUser("night", "short", "short", "viewer")
        verify(Users.dialogError.indexOf("8 characters") >= 0)
        Users.createUser("night", "guard-password", "guard-password", "viewer")
        tryCompare(Users, "dialog", "", 3000)
        tryVerify(() => rowOf("night") >= 0, 3000)
        Users.selectUser(rowOf("night"))
        CommandRegistry.trigger("item.delete")
        tryCompare(Users, "dialog", "delete")
        verify(Users.deleteQuestion.indexOf("night") >= 0)
        Users.confirmDelete()
        tryVerify(() => rowOf("night") < 0, 3000)
    }

    function test_5_addingARoleShowsTheServersAnswer() {
        Shell.setSection("users", "roles")
        compare(Users.addText, "Add role")
        Users.add()
        tryVerify(() => Users.noticeText.length > 0, 3000)
        verify(Users.noticePro)
        Users.dismissNotice()
        Users.selectRole("auditor")
        verify(Users.currentRolePermissions.indexOf("View activity log") >= 0)
        Shell.setSection("users", "users")
    }

    function test_6_directoryPagesSayWhatTheServerOffers() {
        Shell.setSection("users", "ldap")
        compare(Users.pageText.title, "LDAP")
        verify(findChild(app, "usersPageTitle").visible)
        Shell.setSection("users", "users")
    }
}
