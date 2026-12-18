// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// A tile whose live stream stalls must show "Connecting…" again, and keeps
// showing it while a failed restream request waits to be retried.
TestCase {
    id: testCase
    name: "MatrixViewStallReconnect"
    width: 1280
    height: 800
    visible: true
    when: windowShown

    MatrixView {
        id: matrixView
        anchors.fill: parent
    }

    property string cameraId: ""
    property string tileId: ""

    function initTestCase() {
        TileLayoutModel.activeSiteId = "qmltest-site-" + Date.now();
        cameraId = "qmltest-stall-cam-" + Date.now();
        CameraModel.insertTestCamera(cameraId, "Stall Camera");
        tileId = TileLayoutModel.addTile();
        TileLayoutModel.assignCamera(tileId, cameraId);
    }

    function tileParts() {
        const tileItem = findChild(matrixView, "matrixTile_" + tileId);
        verify(tileItem !== null, "matrix tile not found");
        const cameraTile = findChild(tileItem, "matrixTileCameraStream");
        verify(cameraTile !== null, "camera tile stream not found");
        const sink = findChild(cameraTile, "cameraTileLiveSink");
        verify(sink !== null, "live sink not found");
        return { cameraTile: cameraTile, sink: sink };
    }

    function test_stalledStreamShowsConnectingAgain() {
        const parts = tileParts();
        CameraModel.setRestreamUrlForTest(cameraId, "rtsp://restream.test/stall", true);
        // Stands in for a stream that was playing and then froze.
        parts.cameraTile.connectionState = "connected";

        parts.sink.stalled();

        compare(parts.cameraTile.connectionState, "connecting",
                "a stalled stream must show Connecting instead of its frozen last frame");
    }

    // The backoff itself is tested on MatrixViewModel in tests/unit.
    function test_aPendingRetryKeepsTheTileConnecting() {
        const parts = tileParts();

        CameraModel.restreamStartFailed(cameraId, true);
        verify(parts.cameraTile.awaitingRestream,
               "the tile must keep showing Connecting while a retry is pending");

        CameraModel.setRestreamUrlForTest(cameraId, "rtsp://restream.test/back", true);
        verify(!parts.cameraTile.awaitingRestream, "a successful restream must cancel the pending retry");
    }
}
