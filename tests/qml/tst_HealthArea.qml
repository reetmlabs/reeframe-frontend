// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// System health against the fake backend: the status, the cards and their
// severity, the inspector's detail, and the server log with its level
// filter, search and follow.
TestCase {
    id: testCase
    name: "HealthArea"
    width: 1400
    height: 900
    visible: true
    when: windowShown

    property string siteId: ""
    property bool inspectorWas: false

    App { id: app; anchors.fill: parent }

    function initTestCase() {
        siteId = SiteManager.addSite("Health Site " + Date.now())
        SiteManager.addNode(siteId, ScenarioBackend.url)
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(siteId)
        const client = SiteManager.clientForSite(siteId)
        client.signIn("admin", "e2e-password")
        tryCompare(client, "permissionsKnown", true, 5000)
        Shell.setSection("health", "overview")
        Shell.currentArea = "health"
        // The inspector is kept per area: open this area's, not Live's.
        inspectorWas = Shell.inspectorVisible
        Shell.inspectorVisible = true
    }

    function cleanupTestCase() {
        Health.follow = false
        Shell.inspectorVisible = inspectorWas
        Shell.currentArea = "live"
        SiteManager.removeSite(siteId)
        CameraModel.clearTestCameras()
    }

    function cardOf(id) {
        for (const c of Health.cards)
            if (c.cardId === id)
                return c
        return null
    }

    function test_1_statusAndCards() {
        tryCompare(Health, "statusText", "OK", 5000)
        verify(Health.summaryText.indexOf("Version 0.4.0-e2e") === 0)
        compare(Health.cards.length, 6)
        compare(cardOf("memory").value, "63 %")
        compare(cardOf("database").tone, "ok")
        verify(findChild(app, "healthCard_storage") !== null)
    }

    function test_2_aCardShowsItsDetail() {
        mouseClick(findChild(app, "healthCard_cameras"))
        compare(Health.currentCard, "cameras")
        compare(Health.detail.title, "Recording")
        verify(Health.detail.rows.length >= 2)
        verify(Health.detail.advice.length > 0)
    }

    function test_3_theServerLogFiltersAndSearches() {
        Shell.setSection("health", "logs")
        tryVerify(() => Health.logs.rowCount() === 2, 5000)
        Health.logLevel = "warn"
        tryVerify(() => Health.logs.rowCount() === 1, 3000)
        Health.logLevel = "info"
        tryVerify(() => Health.logs.rowCount() === 2, 3000)
        Health.logQuery = "listening"
        compare(Health.logs.rowCount(), 1)
        Health.selectLog(0)
        compare(Health.detail.title, "Log line")
        compare(Health.detail.subtitle, "listening")
        Health.logQuery = ""
        verify(Health.logText().indexOf("camera reconnecting") > 0)
    }

    function test_4_followAsksOnlyForNewerLines() {
        Health.setIntervalsForTest(10000, 100)
        Health.follow = true
        wait(350)
        Health.follow = false
        compare(Health.logs.rowCount(), 2)
        Shell.setSection("health", "overview")
    }
}
