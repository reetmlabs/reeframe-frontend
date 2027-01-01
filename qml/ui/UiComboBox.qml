// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// A compact combo box for toolbars and forms. model: [{value, text}] by
// default; set textRole and valueRole for other shapes. value follows the
// chosen entry; set it to choose one.
ComboBox {
    id: root

    property var value
    property string label: ""
    signal chosen(var value)

    textRole: "text"
    valueRole: "value"
    implicitHeight: Theme.controlHeight
    implicitWidth: Math.max(140 * Theme.scale, contentItem.implicitWidth + indicatorIcon.width + Theme.spaceL)
    font.pixelSize: Theme.fontS
    // count is read so the choice follows a model that arrives later.
    currentIndex: count > 0 ? Math.max(0, indexOfValue(root.value)) : -1

    onActivated: index => root.chosen(valueAt(index))

    Accessible.role: Accessible.ComboBox
    Accessible.name: root.label.length > 0 ? root.label : displayText
    // With a label as its name, the choice is said as its description.
    Accessible.description: root.label.length > 0 ? displayText : ""

    background: Rectangle {
        radius: Theme.radiusS
        color: root.hovered ? Theme.bgHover : "transparent"
        border.color: root.visualFocus ? Theme.focus : Theme.border
        border.width: root.visualFocus ? 2 : 1
    }

    contentItem: Text {
        leftPadding: Theme.spaceS
        rightPadding: indicatorIcon.width + Theme.spaceS
        text: root.displayText
        font: root.font
        color: Theme.textPrimary
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: TblIcon {
        id: indicatorIcon
        x: root.width - width - Theme.spaceS
        anchors.verticalCenter: parent.verticalCenter
        source: "qrc:/tb/chevron-down.svg"
        size: Theme.iconS - 2
        color: Theme.textSecondary
    }

    delegate: ItemDelegate {
        id: entry
        required property var model
        required property int index
        width: ListView.view ? ListView.view.width : root.width
        height: Theme.rowHeight
        highlighted: root.highlightedIndex === entry.index
        // Also the entry's accessible name.
        text: entry.model[root.textRole]
        contentItem: Text {
            text: entry.text
            font.pixelSize: Theme.fontS
            color: Theme.textPrimary
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle { color: entry.highlighted ? Theme.bgHover : "transparent" }
    }

    popup: Popup {
        y: root.height + 2
        width: Math.max(root.width, 200 * Theme.scale)
        // Keeps the list inside the window, also for a box at its right edge.
        margins: Theme.spaceXs
        implicitHeight: Math.min(contentItem.implicitHeight + 2, 360 * Theme.scale)
        padding: 1
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: root.popup.visible ? root.delegateModel : null
            currentIndex: root.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator {}
        }
        background: Rectangle {
            color: Theme.bgRaised
            border.color: Theme.border
            radius: Theme.radiusS
        }
    }
}
