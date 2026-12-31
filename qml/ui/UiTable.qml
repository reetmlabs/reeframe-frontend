// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import Reeframe

// A sortable table with a sticky header, virtualised: only rows on screen
// exist. Give it a list model and the roles to show; a header click sorts
// (RoleTableModel, C++). Rows select with click, Ctrl+click and
// Shift+click; Up and Down move, Enter activates.
FocusScope {
    id: root

    property alias source: table.source
    // [{ role: "name", title: "Name", width: 160 }, ...]; the last column
    // takes what is left. toneRole names a role whose value (recording,
    // warning, muted) puts a status dot before the text.
    property var columns: []
    property string accessibleName: ""
    readonly property alias tableModel: table
    readonly property alias selection: selectionModel
    property alias currentRow: view.currentRow
    // Shown in the middle when there are no rows.
    property string emptyText: ""

    // A row was double-clicked or Enter was pressed on it; sourceRow is the
    // row in the list model.
    signal activated(int sourceRow)
    // The selection changed; rows of the list model.
    signal selectedRowsChanged(var sourceRows)

    implicitWidth: 400
    implicitHeight: 240
    activeFocusOnTab: true

    RoleTableModel {
        id: table
        columnSpecs: root.columns
        unitScale: Theme.scale
    }

    ItemSelectionModel {
        id: selectionModel
        model: table
        onSelectionChanged: root.selectedRowsChanged(table.sourceRows(selectionModel.selectedIndexes))
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bgWork
        border.color: root.activeFocus ? Theme.focus : Theme.border
        border.width: root.activeFocus ? 2 : 1
        radius: Theme.radiusS
    }

    HorizontalHeaderView {
        id: header
        objectName: "tableHeader"
        syncView: view
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
        clip: true
        delegate: AbstractButton {
            id: headerCell
            required property int column
            implicitHeight: Theme.controlHeight
            implicitWidth: table.columnWidth(column, view.width)
            focusPolicy: Qt.NoFocus
            hoverEnabled: true
            readonly property bool sorted: table.sortColumn === column
            Accessible.role: Accessible.ColumnHeader
            Accessible.name: table.title(column)
            Accessible.description: sorted ? (table.ascending ? qsTr("Sorted ascending") : qsTr("Sorted descending")) : ""
            onClicked: table.toggleSort(column)
            background: Rectangle {
                color: headerCell.hovered ? Theme.bgHover : Theme.bgPanel
                Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.border }
            }
            contentItem: Row {
                leftPadding: Theme.spaceS
                spacing: Theme.spaceXs
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    objectName: "tableHeaderTitle"
                    text: table.title(headerCell.column)
                    font.pixelSize: Theme.fontXs
                    font.weight: Font.DemiBold
                    color: Theme.textSecondary
                }
                TblIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: headerCell.sorted
                    source: table.ascending ? "qrc:/tb/arrow-up.svg" : "qrc:/tb/arrow-down.svg"
                    size: Theme.iconS - 4
                    color: Theme.textSecondary
                }
            }
        }
    }

    TableView {
        id: view
        objectName: "tableView"
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; margins: 1 }
        clip: true
        model: table
        selectionModel: selectionModel
        selectionBehavior: TableView.SelectRows
        selectionMode: TableView.ExtendedSelection
        keyNavigationEnabled: true
        // Clicks select through clickRow, with Ctrl and Shift.
        pointerNavigationEnabled: false
        boundsBehavior: Flickable.StopAtBounds
        columnWidthProvider: (column) => table.columnWidth(column, view.width)
        rowHeightProvider: () => Theme.rowHeight
        onWidthChanged: forceLayout()
        focus: true
        Accessible.role: Accessible.Table
        Accessible.name: root.accessibleName

        ScrollBar.vertical: ScrollBar {}

        Text {
            objectName: "tableEmpty"
            anchors.centerIn: parent
            width: parent.width - Theme.spaceXl * 2
            visible: view.rows === 0 && root.emptyText.length > 0
            text: root.emptyText
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
        }

        Keys.onReturnPressed: if (view.currentRow >= 0) root.activated(table.sourceRow(view.currentRow))
        Keys.onUpPressed: (event) => table.moveTo(selectionModel, Math.max(0, view.currentRow - 1), event.modifiers)
        Keys.onDownPressed: (event) => table.moveTo(selectionModel, Math.min(view.rows - 1, view.currentRow + 1), event.modifiers)

        delegate: Rectangle {
            id: cell
            required property var display
            required property string tone
            required property int row
            required property int column
            required property bool selected
            required property bool current
            objectName: "cell_" + row + "_" + column
            color: cell.selected ? Theme.bgSelected : (cell.row % 2 ? Theme.bgPanel : Theme.bgWork)
            Accessible.role: Accessible.Cell
            Accessible.name: String(cell.display === undefined ? "" : cell.display)
            Accessible.selected: cell.selected

            Rectangle {
                anchors.fill: parent
                visible: cell.current && view.activeFocus && cell.column === 0
                color: "transparent"
                border.color: Theme.focus
                border.width: 1
            }
            Rectangle {
                id: dot
                visible: cell.tone.length > 0
                anchors { left: parent.left; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                width: 7
                height: 7
                radius: 3.5
                color: cell.tone === "recording" ? Theme.danger
                     : cell.tone === "warning" ? Theme.warning
                     : cell.tone === "ok" ? Theme.ok : Theme.textTertiary
            }
            Text {
                anchors { fill: parent; leftMargin: dot.visible ? Theme.spaceS * 2 + dot.width : Theme.spaceS
                          rightMargin: Theme.spaceS }
                verticalAlignment: Text.AlignVCenter
                text: cell.display === undefined ? "" : String(cell.display)
                elide: Text.ElideRight
                font.pixelSize: Theme.fontS
                color: Theme.textPrimary
            }
            TapHandler {
                id: tap
                acceptedModifiers: Qt.KeyboardModifierMask
                onTapped: {
                    view.forceActiveFocus()
                    table.clickRow(selectionModel, cell.row, tap.point.modifiers)
                }
                onDoubleTapped: root.activated(table.sourceRow(cell.row))
            }
        }
    }
}
