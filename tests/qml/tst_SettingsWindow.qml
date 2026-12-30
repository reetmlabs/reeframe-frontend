// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The Settings window: opening with Ctrl+, , sections, finding a setting,
// changes applying at once, the license from the server and changing the
// password.
TestCase {
    id: testCase
    name: "SettingsWindow"
    width: 1300
    height: 860
    visible: true
    when: windowShown

    property string siteId: ""

    App { id: app; anchors.fill: parent }

    function initTestCase() {
        siteId = SiteManager.addSite("Settings Site " + Date.now())
        SiteManager.addNode(siteId, ScenarioBackend.url)
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(siteId)
        const client = SiteManager.clientForSite(siteId)
        client.signIn("admin", "e2e-password")
        tryCompare(client, "permissionsKnown", true, 5000)
    }

    function cleanupTestCase() {
        Preferences.open = false
        AppPrefs.theme = "dark"
        AppPrefs.jumpSeconds = 10
        AppPrefs.nameStrip = true
        SiteManager.removeSite(siteId)
        CameraModel.clearTestCameras()
    }

    function cleanup() {
        Preferences.query = ""
        Preferences.open = false
    }

    // Delegates in the Flickable are visual children only, which findChild
    // doesn't walk.
    function byName(item, name) {
        for (const c of item.children) {
            if (c.objectName === name)
                return c
            const found = byName(c, name)
            if (found)
                return found
        }
        return null
    }
    function rowOf(key) { return byName(findChild(app, "settingsView"), "setting_" + key) }

    function test_1_ctrlCommaOpensOnAppearance() {
        keyClick(Qt.Key_Comma, Qt.ControlModifier)
        tryCompare(Preferences, "open", true)
        compare(findChild(app, "settingsHeading").text, "Appearance")
        verify(rowOf("app:theme") !== null)
        keyClick(Qt.Key_Escape)
        tryCompare(Preferences, "open", false)
    }

    function test_2_aChoiceAppliesAtOnce() {
        Preferences.open = true
        Preferences.current = "playback"
        tryVerify(() => rowOf("app:jumpSeconds") !== null)
        const segmented = byName(rowOf("app:jumpSeconds"), "segment_2")
        mouseClick(segmented)
        compare(AppPrefs.jumpSeconds, 30)
        compare(rowOf("app:jumpSeconds").valueIndex, 2)
    }

    function test_3_aSwitchAppliesAtOnce() {
        Preferences.open = true
        Preferences.current = "live"
        compare(AppPrefs.nameStrip, true)
        Preferences.setValue("app:nameStrip", false)
        compare(AppPrefs.nameStrip, false)
        compare(rowOf("app:nameStrip").value, false)
        AppPrefs.nameStrip = true
    }

    function test_4_customTextAddsItsRow() {
        Preferences.open = true
        Preferences.current = "live"
        const before = OverlayPrefs.slotTl
        verify(rowOf("overlay:customTl") === null)
        Preferences.setValue("overlay:slotTl", "custom")
        tryVerify(() => rowOf("overlay:customTl") !== null)
        Preferences.setValue("overlay:slotTl", before)
        tryVerify(() => rowOf("overlay:customTl") === null)
    }

    function test_5_findListsMatchesFromEverySection() {
        Preferences.open = true
        const find = findChild(app, "settingsFind")
        find.field.forceActiveFocus()
        for (const ch of "jump")
            keyClick(ch)
        compare(Preferences.query, "jump")
        // The playback row and the two keyboard commands.
        verify(rowOf("app:jumpSeconds") !== null)
        verify(rowOf("command:seek.back") !== null)
        compare(rowOf("app:jumpSeconds").sectionTitle, "Playback")
    }

    function test_6_licenseComesFromTheServer() {
        Preferences.open = true
        Preferences.current = "license"
        tryVerify(() => rowOf("license:edition") !== null, 3000)
        compare(rowOf("license:edition").value, "Community")
    }

    function test_7_changingThePassword() {
        Preferences.open = true
        Preferences.current = "account"
        compare(rowOf("account:user").value, "admin (Admin)")
        const change = byName(rowOf("account:password"), "settingAction_account:password")
        tryVerify(() => change.width > 0 && change.height > 0)
        waitForRendering(change)
        mouseClick(change)
        tryCompare(Preferences, "passwordOpen", true)
        Preferences.changePassword("wrong", "new-password-1", "new-password-1")
        tryVerify(() => Preferences.passwordError.indexOf("current password is wrong") >= 0, 3000)
        Preferences.changePassword("e2e-password", "short", "short")
        verify(Preferences.passwordError.indexOf("8 characters") >= 0)
        Preferences.changePassword("e2e-password", "new-password-1", "new-password-1")
        tryCompare(Preferences, "passwordOpen", false, 3000)
        // Put it back for the other tests.
        Preferences.changePassword("new-password-1", "e2e-password", "e2e-password")
        tryCompare(Preferences, "passwordBusy", false, 3000)
        compare(Preferences.passwordError, "")
    }

    function test_8_aboutShowsTheLogoInTheThemesColors() {
        Preferences.open = true
        Preferences.current = "about"
        tryVerify(() => byName(findChild(app, "settingsView"), "aboutLogo") !== null)
        const logo = byName(findChild(app, "settingsView"), "aboutLogo")
        tryCompare(logo, "status", Image.Ready)
        verify(String(logo.source).indexOf("horizontal-color-on-dark") > 0)
        AppPrefs.theme = "light"
        verify(String(logo.source).indexOf("horizontal-color-on-light") > 0)
        AppPrefs.theme = "dark"
        // A search never lists the logo row.
        Preferences.query = "Reeframe"
        verify(byName(findChild(app, "settingsView"), "aboutLogo") === null)
    }
}
