// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import Reeframe

// A tree, virtualised, with optional check boxes (TreeListModel, C++).
// Right and Left open and close an item, Space checks it, Enter activates.
// Items can be dragged out when dragKeys is set.
FocusScope {
    id: root

    property alias model: view.model
    property string accessibleName: ""
    // Drag keys, e.g. ["cameraId"]; empty: items aren't dragged.
    property var dragKeys: []
    property alias currentRow: view.currentRow

    signal activated(string itemId)

    implicitWidth: 260
    implicitHeight: 240
    activeFocusOnTab: true

    TreeView {
        id: view
        objectName: "treeView"
        anchors.fill: parent
        clip: true
        focus: true
        keyNavigationEnabled: true
        boundsBehavior: Flickable.StopAtBounds
        selectionModel: ItemSelectionModel {}
        Accessible.role: Accessible.Tree
        Accessible.name: root.accessibleName

        ScrollBar.vertical: ScrollBar {}

        Keys.onPressed: (event) => {
            const index = view.index(view.currentRow, 0)
            if (event.key === Qt.Key_Space && view.model.data(index, TreeListModel.CheckableRole)) {
                view.model.toggle(index)
                event.accepted = true
            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                root.activated(view.model.data(index, TreeListModel.IdRole))
                event.accepted = true
            }
        }

        delegate: Item {
            id: item
            required property TreeView treeView
            required property bool isTreeNode
            required property bool expanded
            required property bool hasChildren
            required property int depth
            required property int row
            required property bool current
            required property string display
            required property string itemId
            required property string iconName
            required property bool checkable
            required property int checkState
            required property string checkText

            objectName: "treeItem_" + itemId
            implicitWidth: view.width
            implicitHeight: Theme.rowHeight

            Accessible.role: Accessible.TreeItem
            Accessible.name: display
            Accessible.description: item.hasChildren
                ? (item.expanded ? qsTr("expanded") : qsTr("collapsed")) + (item.checkable ? ", " + item.checkText : "")
                : item.checkText

            Rectangle {
                anchors.fill: parent
                color: item.current ? Theme.bgSelected : hover.hovered ? Theme.bgHover : "transparent"
                border.color: Theme.focus
                border.width: item.current && view.activeFocus ? 1 : 0
            }
            HoverHandler { id: hover }

            Row {
                anchors { left: parent.left; leftMargin: Theme.spaceXs + item.depth * Theme.spaceL
                          verticalCenter: parent.verticalCenter }
                spacing: Theme.spaceXs

                AbstractButton {
                    objectName: "treeExpand_" + item.itemId
                    width: Theme.iconS
                    height: Theme.iconS
                    focusPolicy: Qt.NoFocus
                    opacity: item.hasChildren ? 1 : 0
                    enabled: item.hasChildren
                    Accessible.ignored: true
                    onClicked: view.toggleExpanded(item.row)
                    TblIcon {
                        anchors.centerIn: parent
                        source: item.expanded ? "qrc:/tb/chevron-down.svg" : "qrc:/tb/chevron-right.svg"
                        size: Theme.iconS - 2
                        color: Theme.textSecondary
                    }
                }
                AbstractButton {
                    objectName: "treeCheck_" + item.itemId
                    visible: item.checkable
                    width: Theme.iconS
                    height: Theme.iconS
                    focusPolicy: Qt.NoFocus
                    Accessible.ignored: true
                    onClicked: view.model.toggle(view.index(item.row, 0))
                    TblIcon {
                        anchors.centerIn: parent
                        source: item.checkState === Qt.Checked ? "qrc:/tb/square-check.svg"
                              : item.checkState === Qt.PartiallyChecked ? "qrc:/tb/square-minus.svg"
                              : "qrc:/tb/square.svg"
                        size: Theme.iconS
                        color: item.checkState === Qt.Unchecked ? Theme.textSecondary : Theme.accent
                    }
                }
                TblIcon {
                    visible: item.iconName.length > 0
                    anchors.verticalCenter: parent.verticalCenter
                    source: item.iconName.length > 0 ? "qrc:/tb/" + item.iconName + ".svg" : ""
                    size: Theme.iconS
                    color: Theme.textSecondary
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: item.display
                    font.pixelSize: Theme.fontS
                    color: Theme.textPrimary
                }
            }

            TapHandler {
                onTapped: view.selectionModel.setCurrentIndex(view.index(item.row, 0), ItemSelectionModel.ClearAndSelect)
                onDoubleTapped: item.hasChildren ? view.toggleExpanded(item.row) : root.activated(item.itemId)
            }

            Drag.active: dragHandler.active
            Drag.keys: root.dragKeys
            Drag.mimeData: ({ "text/plain": item.itemId })
            Drag.dragType: Drag.Automatic
            DragHandler {
                id: dragHandler
                enabled: root.dragKeys.length > 0 && !item.hasChildren
                target: null
            }
        }
    }
}
