// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The base controls on their own: keys, names and signals.
TestCase {
    id: testCase
    name: "BaseControls"
    width: 600
    height: 700
    visible: true
    when: windowShown

    Column {
        width: parent.width
        spacing: 8

        UiSlider { id: slider; from: 0; to: 100; value: 50; unit: "%"; accessibleName: "Opacity" }
        UiSegmentedControl {
            id: segments
            options: ["Lanes", "Thumbnails"]
            accessibleName: "View"
            onActivated: (index) => currentIndex = index
        }
        UiChip { id: chip; text: "Camera: Lobby" }
        UiProgressBar { id: progress; value: 0.45; accessibleName: "Export" }
        UiBanner { id: banner; width: parent.width; kind: "warning"; text: "Connection lost"; actionText: "Retry" }
        Sparkline { id: spark; width: 80; height: 20; values: [1, 3, 2]; color: Theme.accent }
        UiTable {
            id: tableControl
            width: 400
            height: 150
            accessibleName: "Cameras"
            source: ListModel {
                ListElement { name: "Gate"; bitrate: 2000 }
                ListElement { name: "Atrium"; bitrate: 4000 }
            }
            columns: [{ role: "name", title: "Name", width: 160 }, { role: "bitrate", title: "Bitrate", width: 80 }]
        }
        UiTree {
            id: tree
            width: 300
            height: 120
            accessibleName: "Groups"
            model: TreeListModel {
                items: [{ id: "hq", text: "HQ", checkable: true,
                          children: [{ id: "lobby", text: "Lobby", checkable: true }] }]
            }
        }
    }

    SignalSpy { id: chipRemoved; target: chip; signalName: "removed" }
    SignalSpy { id: bannerAction; target: banner; signalName: "actionClicked" }
    SignalSpy { id: treeActivated; target: tree; signalName: "activated" }

    function test_sliderSteps() {
        slider.forceActiveFocus()
        keyClick(Qt.Key_Right)
        compare(slider.value, 51)
        keyClick(Qt.Key_PageUp)
        compare(slider.value, 61)
        compare(slider.Accessible.description, "61%")
    }

    function test_segmentsMoveWithArrows() {
        segments.forceActiveFocus()
        keyClick(Qt.Key_Right)
        compare(segments.currentIndex, 1)
        const first = findChild(segments, "segment_0")
        mouseClick(first)
        compare(segments.currentIndex, 0)
        compare(first.Accessible.selected, true)
    }

    function test_chipRemovesWithItsButtonOrDelete() {
        mouseClick(findChild(chip, "chipRemove"))
        compare(chipRemoved.count, 1)
        chip.forceActiveFocus()
        verify(chip.activeFocus, "chip focus")
        keyClick(Qt.Key_Delete)
        compare(chipRemoved.count, 2)
    }

    function test_progressSaysHowFar() {
        compare(progress.Accessible.description, "45 %")
        progress.indeterminate = true
        compare(progress.Accessible.description, "Working")
    }

    function test_bannerActionAndClose() {
        verify(banner.visible)
        mouseClick(findChild(banner, "bannerAction"))
        compare(bannerAction.count, 1)
        compare(banner.Accessible.name, "Connection lost")
    }

    function test_tableSortsOnHeaderClick() {
        const table = tableControl.tableModel
        tryVerify(() => table.rowCount() === 2)
        compare(table.data(table.index(0, 0)), "Gate")
        table.toggleSort(0)
        compare(table.data(table.index(0, 0)), "Atrium")
        // The view lays the sorted rows out on its next polish.
        // Ask the view: delegates waiting for reuse keep their old names.
        const view = findChild(tableControl, "tableView")
        tryVerify(() => {
            const cell = view.itemAtCell(0, 0)
            return cell !== null && cell.Accessible.name === "Atrium"
        })
    }

    function test_tableHeaderShowsEachColumnsTitle() {
        const header = findChild(tableControl, "tableHeader")
        tryVerify(() => header.itemAtCell(1, 0) !== null)
        for (const [column, title] of [[0, "Name"], [1, "Bitrate"]]) {
            const cell = header.itemAtCell(column, 0)
            compare(cell.Accessible.name, title)
            compare(findChild(cell, "tableHeaderTitle").text, title)
        }
        mouseClick(header.itemAtCell(1, 0))
        compare(tableControl.tableModel.sortColumn, 1)
        // Descending, then unsorted again for the other tests.
        tableControl.tableModel.toggleSort(1)
        tableControl.tableModel.toggleSort(1)
        compare(tableControl.tableModel.sortColumn, -1)
    }

    function test_tableCtrlClickAddsARow() {
        const view = findChild(tableControl, "tableView")
        tryVerify(() => view.itemAtCell(0, 0) !== null && view.itemAtCell(0, 1) !== null)
        mouseClick(view.itemAtCell(0, 0))
        compare(tableControl.selection.selectedIndexes.length, 2)
        mouseClick(view.itemAtCell(0, 1), undefined, undefined, Qt.LeftButton, Qt.ControlModifier)
        // Both rows, each with its two cells.
        compare(tableControl.selection.selectedIndexes.length, 4)
    }

    function test_treeChecksWithSpace() {
        tree.forceActiveFocus()
        const view = findChild(tree, "treeView")
        view.selectionModel.setCurrentIndex(view.index(0, 0), 0x0001)
        keyClick(Qt.Key_Space)
        compare(tree.model.checkedIds, ["lobby"])
        tryVerify(() => findChild(tree, "treeItem_hq") !== null)
        compare(findChild(tree, "treeItem_hq").Accessible.description, "collapsed, checked")
    }

    function test_treeEnterActivatesTheItemsId() {
        tree.forceActiveFocus()
        const view = findChild(tree, "treeView")
        view.selectionModel.setCurrentIndex(view.index(0, 0), 0x0001)
        treeActivated.clear()
        keyClick(Qt.Key_Return)
        compare(treeActivated.count, 1)
        compare(treeActivated.signalArguments[0][0], "hq")
    }
}
