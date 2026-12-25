// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// Direct mode holds any number of sites, each with its own sign-in, so the
// header's "+ Add Site" stays available once sites exist. In Coordinator mode
// it registers a site on the Coordinator, so it waits for the sign-in there.
TestCase {
    id: testCase
    name: "AddSiteDirectMode"
    width: 1280
    height: 800
    visible: true
    when: windowShown

    SiteManagerView { id: siteView; anchors.fill: parent }

    property var _localSiteIds: []

    function clearAllConnections() {
        const urls = CoordinatorManager.urls();
        for (let i = 0; i < urls.length; i++)
            CoordinatorManager.removeConnection(urls[i]);
    }

    function initTestCase() { clearAllConnections(); }

    function cleanup() {
        SiteManager.clearRemoteSitesForTest();
        clearAllConnections();
        for (const id of testCase._localSiteIds)
            SiteManager.removeSite(id);
        testCase._localSiteIds = [];
        wait(50);
    }

    function test_buttonVisibleInLocalModeWithNoSites() {
        const btn = findChild(siteView, "addSiteButton");
        verify(btn !== null, "add site button not found");
        tryCompare(btn, "visible", true);
    }

    function test_buttonStaysVisibleWithSeveralDirectSites() {
        const btn = findChild(siteView, "addSiteButton");
        testCase._localSiteIds = [SiteManager.addSite("Direct A " + Date.now()),
                                  SiteManager.addSite("Direct B " + Date.now())];
        compare(testCase._localSiteIds.filter(id => id.length > 0).length, 2);
        wait(50);
        compare(btn.visible, true);
        compare(Sites.canAddSite, true);
    }

    function test_directModeOffersTheCoordinatorOnlyThroughTheConfirm() {
        testCase._localSiteIds = [SiteManager.addSite("Direct C " + Date.now())];
        const sw = findChild(siteView, "switchConnectionModeButton");
        tryCompare(sw, "visible", true);
        compare(sw.text, qsTr("Use a Coordinator instead…"));
        mouseClick(sw);
        tryCompare(Connection, "confirmOpen", true);
        verify(Connection.confirmText.indexOf("Direct C") >= 0);
        Connection.cancelSwitch();
        compare(CoordinatorManager.isCoordinatorMode, false);
    }

    function test_addSiteOpensTheDialogThroughTheConnectionMode() {
        mouseClick(findChild(siteView, "addSiteButton"));
        tryCompare(Connection, "pendingAdd", "site");
        const dialog = findChild(siteView, "addSiteDialog");
        tryCompare(dialog, "opened", true);
        dialog.close();
        tryCompare(Connection, "pendingAdd", "");
    }

    function test_buttonWaitsForTheCoordinatorSignIn() {
        const btn = findChild(siteView, "addSiteButton");
        tryCompare(btn, "visible", true);

        const url = "https://coord-" + Date.now() + "-" + Math.random() + ".test";
        CoordinatorManager.addConnection(url);
        tryCompare(CoordinatorManager, "isCoordinatorMode", true);
        tryCompare(btn, "visible", false);

        SiteManager.seedRemoteSiteForTest(url, "qmltest-be-limit", "Remote", "http://127.0.0.1:1");
        wait(50);
        compare(btn.visible, false);
    }
}
