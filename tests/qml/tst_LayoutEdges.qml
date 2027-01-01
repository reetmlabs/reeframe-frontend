// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// Layout at the window's edges: the icon column in a low window, and a
// choice list opened next to the window's right edge.
TestCase {
    id: testCase
    name: "LayoutEdges"
    width: 1100
    height: 400
    visible: true
    when: windowShown

    App { id: app; anchors.fill: parent }

    property string siteId: ""

    function cleanup() {
        if (testCase.siteId.length > 0) {
            SiteManager.removeSite(testCase.siteId)
            testCase.siteId = ""
        }
        Shell.currentArea = "live"
    }

    // rect of item in the coordinates of other.
    function rectIn(item, other) {
        const p = item.mapToItem(other, 0, 0)
        return Qt.rect(p.x, p.y, item.width, item.height)
    }

    function test_theIconColumnScrollsAboveSettingsInALowWindow() {
        const rail = findChild(app, "iconRail")
        const areas = findChild(rail, "railAreas")
        const settings = findChild(rail, "railButton_settings")
        verify(areas, "the areas are in their own list")
        verify(areas.clip)
        waitForPolish(testCase.Window.window)

        // Settings stays inside the column, and the list ends above it.
        const settingsRect = rectIn(settings, rail)
        verify(settingsRect.y + settingsRect.height <= rail.height)
        const listRect = rectIn(areas, rail)
        verify(listRect.y + listRect.height <= settingsRect.y)

        // 400 px is too low for every area: the list scrolls to the last one.
        verify(areas.contentHeight > areas.height)
        verify(areas.interactive)
        const last = findChild(rail, "railButton_health")
        areas.contentY = areas.contentHeight - areas.height
        const lastRect = rectIn(last, areas)
        verify(lastRect.y >= 0)
        verify(lastRect.y + lastRect.height <= areas.height + 0.5)
    }

    function test_theLiveVideoChoiceListStaysInsideTheWindow() {
        testCase.siteId = SiteManager.addSite("Edge Test Depot")
        Shell.currentArea = "sites"
        let choice = null
        tryVerify(() => (choice = findChild(app, "siteLiveVideo_" + testCase.siteId)) !== null
                        && choice.visible && choice.width > 0, 5000)
        waitForPolish(testCase.Window.window)
        mouseClick(choice)
        tryVerify(() => choice.popup.opened, 2000)
        const list = choice.popup.contentItem
        const p = list.mapToItem(null, 0, 0)
        verify(p.x >= 0, "the list starts inside the window")
        verify(p.x + list.width <= testCase.width,
               "the list ends at " + (p.x + list.width) + ", past the window's " + testCase.width)
        choice.popup.close()
    }
}
