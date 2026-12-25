// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// In Live with a layout that mixes sites, the status bar's Connection item
// sums up the layout's sites and opens "Sites in this layout"; from there,
// "Sign in to the sites in this layout" opens, and Skip for now closes it.
TestCase {
    id: testCase
    name: "LayoutSites"
    width: 1280
    height: 800
    visible: true
    when: windowShown

    App {
        id: appUnderTest
        anchors.fill: parent
    }

    function initTestCase() {
        CoordinatorManager.removeAll();
        Shell.currentArea = "live";
        CameraModel.insertTestCamera("qmltest-ls-lobby", "Lobby");
        SiteCameras.insertTestCamera("qmltest-ls-site-b", "Depot East", "cam-front", "Depot Front Door");
        TileLayoutModel.activeSiteId = "qmltest-ls-" + Date.now();
        TileLayoutModel.assignCamera(TileLayoutModel.addTile(), "qmltest-ls-lobby");
        TileLayoutModel.assignCamera(TileLayoutModel.addTile(), "cam-front", "qmltest-ls-site-b");
    }

    function cleanupTestCase() {
        LayoutSites.closeSignIn();
        LayoutSites.closePopup();
        SiteCameras.clearTestCameras();
        MultiSite.dismissNotice();
    }

    function test_statusItemOpensTheSitesOfTheLayout() {
        tryCompare(LayoutSites, "mixed", true);
        const item = findChild(appUnderTest, "statusSite");
        tryVerify(() => item.text.indexOf("2 sites in this layout") === 0);
        compare(item.iconName, "world");
        mouseClick(item, item.width / 2, item.height / 2);
        const popup = findChild(appUnderTest, "layoutSitesPopup");
        tryCompare(popup, "visible", true);
        const list = findChild(appUnderTest, "layoutSitesList");
        tryCompare(list, "count", 2);
        verify(findChild(list, "layoutSiteRow_qmltest-ls-site-b") !== null);
        const close = findChild(appUnderTest, "layoutSitesClose");
        mouseClick(close, close.width / 2, close.height / 2);
        tryCompare(popup, "visible", false);
        compare(LayoutSites.popupOpen, false);
    }

    function test_signInDialogOpensAndSkips() {
        LayoutSites.openSignIn();
        const dialog = findChild(appUnderTest, "layoutSignInDialog");
        tryCompare(dialog, "visible", true);
        tryCompare(findChild(appUnderTest, "layoutSignInList"), "count", 2);
        const skip = findChild(appUnderTest, "layoutSignInSkip");
        mouseClick(skip, skip.width / 2, skip.height / 2);
        tryCompare(dialog, "visible", false);
        compare(LayoutSites.signInOpen, false);
    }

    function test_aBannerNamesTheSiteThatCantShowVideo() {
        // The test site isn't one of this app's sites: it reads as removed.
        const banner = findChild(appUnderTest, "siteBanner_qmltest-ls-site-b");
        verify(banner !== null, "a banner for the other site");
        tryCompare(banner, "visible", true);
        verify(banner.Accessible.name.indexOf("Site removed from this app · 1 tile in this layout") === 0);
        compare(findChild(appUnderTest, "siteBannerAction_qmltest-ls-site-b").visible, false);
        compare(findChild(appUnderTest, "siteBannersMore").visible, false);
    }
}
