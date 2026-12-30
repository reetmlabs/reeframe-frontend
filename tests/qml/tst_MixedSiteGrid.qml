// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// A grid that mixes sites, in the whole app: cameras of other sites are
// dragged from the camera panel's Other sites list like the active site's.
// Two sites that don't report Pro run under the "for testing only" label;
// a third site's camera is refused inline (direct mode).
TestCase {
    id: testCase
    name: "MixedSiteGrid"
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
        OverlayPrefs.cameraPanelOpen = true;
        CameraModel.insertTestCamera("qmltest-mix-lobby", "Lobby");
        SiteCameras.insertTestCamera("qmltest-site-b", "Depot East", "cam-front", "Depot Front Door");
        SiteCameras.insertTestCamera("qmltest-site-c", "Warehouse", "cam-front", "Warehouse Front Door");
        wait(50);
    }

    function cleanupTestCase() {
        SiteCameras.clearTestCameras();
        MultiSite.dismissNotice();
    }

    function dragOnto(sourceItem, targetItem, dx) {
        const start = testCase.mapFromItem(sourceItem, sourceItem.width / 2, sourceItem.height / 2);
        const end = testCase.mapFromItem(targetItem, dx, targetItem.height / 2);
        mousePress(testCase, start.x, start.y);
        const steps = 8;
        for (let i = 1; i <= steps; i++) {
            mouseMove(testCase, start.x + (end.x - start.x) * (i / steps),
                      start.y + (end.y - start.y) * (i / steps));
            wait(10);
        }
        mouseRelease(testCase, end.x, end.y);
    }

    function test_twoSitesRunUnderTheLabelAndAThirdIsRefused() {
        TileLayoutModel.activeSiteId = "qmltest-mix-" + Date.now();
        const grid = findChild(appUnderTest, "matrixGridArea");
        const list = findChild(appUnderTest, "otherSitesCameraList");
        tryCompare(list, "visible", true);

        dragOnto(findChild(appUnderTest, "cameraRow_qmltest-mix-lobby"), grid, 60);
        tryVerify(() => TileLayoutModel.rowCount() === 1);
        const label = findChild(appUnderTest, "mixedGridLabel");
        compare(label.visible, false);

        const depot = findChild(appUnderTest, "otherSiteCameraRow_qmltest-site-b_cam-front");
        verify(depot !== null, "the other site's camera is listed");
        // Its site row, grouped by site id, still reads as the site's name.
        const section = findChild(list, "otherSiteSection_qmltest-site-b");
        verify(section !== null, "the other site has a site row");
        compare(section.Accessible.name, "Depot East");
        dragOnto(depot, grid, grid.width / 2);
        tryVerify(() => TileLayoutModel.rowCount() === 2);
        compare(TileLayoutModel.siteIds.length, 2);
        tryCompare(label, "visible", true);
        // The other site's tile names its site and keys its camera by site.
        const names = [];
        let remote = null;
        let local = null;
        for (let i = 0; i < 2; i++) {
            const tile = findChild(appUnderTest, "matrixTile_" + TileLayoutModel.tileIdAt(i));
            const stream = findChild(tile, "matrixTileCameraStream");
            if (stream.siteName.length > 0) {
                names.push(stream.siteName);
                remote = stream;
            } else {
                local = stream;
            }
        }
        // A mixed grid asks every tile for its site badge; the test sites
        // aren't added to this app, so they have no short code to show.
        for (let i = 0; i < 2; i++)
            compare(findChild(appUnderTest, "matrixTile_" + TileLayoutModel.tileIdAt(i)).tileShowSiteBadge, true);
        compare(findChild(local, "tileSiteBadge").visible, false);
        compare(names, ["Depot East"]);
        compare(remote.cameraId, "qmltest-site-b/cam-front");

        // It enlarges like any tile, on its own site's camera.
        const expand = findChild(remote, "expandButton");
        wait(600); // past the double-click interval of the drop's release
        // A tile's actions show while the pointer is over it.
        mouseMove(remote, remote.width / 2, remote.height / 2);
        tryCompare(expand, "visible", true);
        // The action row places its buttons once it shows.
        waitForPolish(expand.parent);
        mouseClick(expand, expand.width / 2, expand.height / 2);
        const stack = findChild(appUnderTest, "overlayStack");
        tryCompare(stack, "depth", 1);
        compare(stack.currentItem.cameraId, "qmltest-site-b/cam-front");
        compare(stack.currentItem.cameraName, "Depot Front Door · Depot East");
        verify(stack.currentItem.borrowedSink !== null, "it borrows the tile's own stream");
        const minimize = findChild(appUnderTest, "minimizeButton");
        mouseClick(minimize, minimize.width / 2, minimize.height / 2);
        tryCompare(stack, "depth", 0);

        const warehouse = findChild(appUnderTest, "otherSiteCameraRow_qmltest-site-c_cam-front");
        dragOnto(warehouse, grid, grid.width - 60);
        const notice = findChild(appUnderTest, "mixedGridNotice");
        tryCompare(notice, "visible", true);
        verify(notice.text.indexOf("Reeframe Pro") >= 0);
        compare(TileLayoutModel.rowCount(), 2);
    }
}
