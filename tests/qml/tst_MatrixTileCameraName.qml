// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// A camera assigned to an empty tile, as a drop from the camera panel does,
// shows its name in the tile right away.
TestCase {
    id: testCase
    name: "MatrixTileCameraName"
    width: 1280
    height: 800
    visible: true
    when: windowShown

    MatrixView {
        id: matrixView
        anchors.fill: parent
    }

    function test_aCameraAssignedToAnEmptyTileShowsItsName() {
        TileLayoutModel.activeSiteId = "qmltest-site-" + Date.now();
        const cameraId = "qmltest-name-cam-" + Date.now();
        CameraModel.insertTestCamera(cameraId, "Loading Dock");
        const tileId = TileLayoutModel.addTile();
        const tileItem = findChild(matrixView, "matrixTile_" + tileId);
        verify(tileItem !== null, "matrix tile not found");

        TileLayoutModel.assignCamera(tileId, cameraId);
        const cameraTile = findChild(tileItem, "matrixTileCameraStream");
        verify(cameraTile !== null, "camera tile stream not found");
        compare(cameraTile.cameraName, "Loading Dock");
    }
}
