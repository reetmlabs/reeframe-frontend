// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// The three columns every area uses: an optional side panel, the work area,
// and an optional inspector. The side panel and inspector open and close
// with Shell.sidePanelVisible and Shell.inspectorVisible (Ctrl+B, Ctrl+I).
// Their contents are created once and kept while hidden.
Item {
    id: root

    property Component side: null
    property Component inspector: null
    // The area's toolbar, which the top bar shows while the area is open.
    property Component toolbar: null
    // Behind the work area: bgWork for pages, bgApp for the camera matrix.
    property color workColor: Theme.bgWork
    default property alias content: work.data

    readonly property bool sideShown: side !== null && Shell.sidePanelVisible
    readonly property bool inspectorShown: inspector !== null && Shell.inspectorVisible
    readonly property alias sideItem: sideLoader.item
    readonly property alias inspectorItem: inspectorLoader.item

    Rectangle {
        id: sidePane
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: root.sideShown ? Theme.sidePanelWidth : 0
        visible: root.sideShown
        color: Theme.bgPanel

        Loader {
            id: sideLoader
            anchors { fill: parent; rightMargin: 1 }
            sourceComponent: root.side
        }

        Rectangle {
            anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
            width: 1
            color: Theme.border
        }
    }

    Rectangle {
        id: inspectorPane
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: root.inspectorShown ? Theme.inspectorWidth : 0
        visible: root.inspectorShown
        color: Theme.bgPanel

        Loader {
            id: inspectorLoader
            anchors { fill: parent; leftMargin: 1 }
            sourceComponent: root.inspector
        }

        Rectangle {
            anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
            width: 1
            color: Theme.border
        }
    }

    Rectangle {
        id: work
        anchors { left: sidePane.right; right: inspectorPane.left; top: parent.top; bottom: parent.bottom }
        color: root.workColor
        clip: true
    }
}
