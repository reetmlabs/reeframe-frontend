// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "../ui"

// The activity log table with its filters, newest first, paged as it scrolls.
ColumnLayout {
    id: root
    spacing: 0

    // Column widths as parts of the row: time, user, action, target, result.
    readonly property var parts: [0.13, 0.17, 0.24, 0.32, 0.14]
    function colWidth(i) { return Math.round(list.width * parts[i]) }

    ProNotice {
        objectName: "auditNotice"
        Layout.fillWidth: true
        text: Audit.noticeSource === "toolbar" ? Audit.noticeText : ""
        pro: Audit.noticePro
        canLearnMore: Audit.canLearnMore
        onLearnMore: Audit.learnMore()
        onDismissed: Audit.dismissNotice()
    }

    Rectangle {
        Layout.fillWidth: true
        visible: Audit.errorText.length > 0
        implicitHeight: visible ? Theme.controlHeight + Theme.spaceS : 0
        color: Theme.dangerSoft
        Accessible.role: Accessible.AlertMessage
        Accessible.name: Audit.errorText
        Text {
            anchors { fill: parent; leftMargin: Theme.spaceM; rightMargin: Theme.spaceM }
            verticalAlignment: Text.AlignVCenter
            text: Audit.errorText
            font.pixelSize: Theme.fontS
            color: Theme.danger
            elide: Text.ElideRight
        }
    }

    // Filters that narrow the table.
    RowLayout {
        Layout.fillWidth: true
        Layout.margins: Theme.spaceS
        spacing: Theme.spaceS
        UiComboBox {
            objectName: "auditActionFilter"
            label: qsTr("Action")
            model: Audit.actions
            textRole: "label"
            valueRole: "name"
            value: Audit.actionFilter
            onChosen: v => Audit.actionFilter = v
        }
        UiComboBox {
            objectName: "auditResultFilter"
            label: qsTr("Result")
            model: Audit.results
            value: Audit.resultFilter
            onChosen: v => Audit.resultFilter = v
        }
        Item { Layout.fillWidth: true }
    }

    // Header
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: Theme.rowHeight
        color: Theme.bgPanel
        Row {
            anchors { fill: parent; leftMargin: Theme.spaceM }
            Repeater {
                model: [qsTr("Time"), qsTr("User"), qsTr("Action"), qsTr("Target"), qsTr("Result")]
                delegate: Text {
                    required property string modelData
                    required property int index
                    width: root.colWidth(index)
                    height: parent.height
                    verticalAlignment: Text.AlignVCenter
                    text: modelData
                    font.pixelSize: Theme.fontXs
                    font.weight: Font.DemiBold
                    font.capitalization: Font.AllUppercase
                    font.letterSpacing: 0.6
                    color: Theme.textTertiary
                    Accessible.role: Accessible.ColumnHeader
                    Accessible.name: modelData
                }
            }
        }
        Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.border }
    }

    ListView {
        id: list
        objectName: "auditTable"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: Audit.events
        currentIndex: Audit.selectedRow
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: true
        focus: true
        ScrollBar.vertical: ScrollBar {}
        Accessible.role: Accessible.Table
        Accessible.name: qsTr("Activity log")

        onCurrentIndexChanged: Audit.selectedRow = currentIndex
        onAtYEndChanged: if (atYEnd && count > 0) Audit.loadMore()

        delegate: Rectangle {
            id: row
            required property int index
            required property string timeText
            required property string userText
            required property string actionText
            required property string targetText
            required property string resultText
            required property string resultState

            width: ListView.view.width
            height: Theme.rowHeight
            color: ListView.isCurrentItem ? Theme.bgSelected : mouse.containsMouse ? Theme.bgHover : "transparent"
            Accessible.role: Accessible.Row
            Accessible.name: actionText + ", " + userText + ", " + timeText + ", " + resultText
            Accessible.selected: ListView.isCurrentItem

            Row {
                anchors { fill: parent; leftMargin: Theme.spaceM }
                Repeater {
                    model: [row.timeText, row.userText, row.actionText, row.targetText]
                    delegate: Text {
                        required property string modelData
                        required property int index
                        width: root.colWidth(index)
                        height: parent.height
                        verticalAlignment: Text.AlignVCenter
                        text: modelData
                        font.pixelSize: Theme.fontS
                        font.features: index === 0 ? { "tnum": 1 } : {}
                        font.weight: index === 2 ? Font.Medium : Font.Normal
                        color: Theme.textPrimary
                        elide: Text.ElideRight
                        rightPadding: Theme.spaceS
                    }
                }
                StatusText {
                    width: root.colWidth(4)
                    height: parent.height
                    text: row.resultText
                    state_: row.resultState
                }
            }
            Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.border }
            MouseArea {
                id: mouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: {
                    list.forceActiveFocus()
                    list.currentIndex = row.index
                }
            }
        }

        footer: Item {
            width: ListView.view.width
            height: Audit.hasMore || Audit.loading ? Theme.rowHeight + Theme.spaceM : 0
            ToolbarButton {
                anchors.centerIn: parent
                objectName: "auditLoadMore"
                visible: Audit.hasMore && !Audit.loading
                text: qsTr("Load more")
                showText: true
                iconName: "chevron-down"
                onClicked: Audit.loadMore()
            }
            BusyIndicator {
                anchors.centerIn: parent
                visible: Audit.loading
                running: visible
                implicitWidth: Theme.iconL
                implicitHeight: Theme.iconL
            }
        }

        Text {
            anchors.centerIn: parent
            visible: Audit.emptyText.length > 0
            text: Audit.emptyText
            font.pixelSize: Theme.fontM
            color: Theme.textSecondary
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
    }

    // A result as a coloured word: green dot for done, a tag otherwise.
    component StatusText: Item {
        id: status
        property string text
        property string state_
        readonly property bool ok: state_ === "ok"
        readonly property color tone: state_ === "danger" ? Theme.danger : Theme.warning

        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.spaceXs + 2
            Rectangle {
                visible: status.ok
                anchors.verticalCenter: parent.verticalCenter
                width: 6; height: 6; radius: 3
                color: Theme.ok
            }
            Text {
                visible: status.ok
                anchors.verticalCenter: parent.verticalCenter
                text: status.text
                font.pixelSize: Theme.fontS
                color: Theme.textPrimary
            }
            Rectangle {
                visible: !status.ok
                anchors.verticalCenter: parent.verticalCenter
                width: tag.implicitWidth + 10
                height: tag.implicitHeight + 2
                radius: 3
                color: status.state_ === "danger" ? Theme.dangerSoft : Theme.warningSoft
                Text {
                    id: tag
                    anchors.centerIn: parent
                    text: status.text
                    font.pixelSize: Theme.fontXs
                    font.weight: Font.Medium
                    color: status.tone
                }
            }
        }
    }
}
