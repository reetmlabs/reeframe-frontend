// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The tile's layout: its actions show on selection (or hover), stay
// reachable on a narrow tile, and its name strip names the camera.
TestCase {
    id: testCase
    name: "CameraTileLayout"
    width: 400
    height: 300
    visible: true
    when: windowShown

    CameraTile {
        id: tile
        width: 320
        height: 180
        cameraId: "qmltest-tile-layout-cam"
        cameraName: "Lobby"
    }

    function cleanup() {
        tile.selected = false
        tile.width = 320
    }

    function test_actionsShowOnlyOnSelectionOrHover() {
        const actions = findChild(tile, "cameraTileActions")
        compare(actions.visible, false)
        tile.selected = true
        compare(actions.visible, true)
        compare(findChild(tile, "expandButton").Accessible.name, "Enlarge")
        compare(findChild(tile, "recordButton").Accessible.name, "Start recording")
    }

    function test_aNarrowTileKeepsEnlargeAndClose() {
        tile.width = 100
        tile.selected = true
        compare(findChild(tile, "expandButton").visible, true)
        compare(findChild(tile, "closeButton").visible, true)
        compare(findChild(tile, "recordButton").visible, false)
    }

    function test_withoutAStreamTheTileSaysSo() {
        const state = findChild(tile, "cameraTileState")
        compare(state.visible, true)
        compare(state.Accessible.name, "No live view")
    }

    function test_theNameStripNamesTheCamera() {
        const strip = findChild(tile, "cameraTileNameStrip")
        compare(strip.visible, true)
        verify(strip.children[0].text === "Lobby")
    }
}
