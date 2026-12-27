// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// This session's exports, above the status bar's Jobs item. The list and
// whether it is open are Jobs (C++).
Popup {
    id: root
    width: Math.round(380 * Theme.scale)
    padding: 0
    visible: Jobs.popupOpen
    onClosed: Jobs.popupOpen = false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

    background: Rectangle {
        color: Theme.bgRaised
        border.color: Theme.border
        radius: Theme.radiusM
    }

    contentItem: Column {
        Accessible.role: Accessible.Dialog
        Accessible.name: qsTr("Exports")

        Item {
            width: root.width
            height: Theme.controlHeight + Theme.spaceS * 2
            Text {
                anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                text: qsTr("Exports")
                font.pixelSize: Theme.fontM
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Row {
                anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                spacing: Theme.spaceXs
                UiButton {
                    objectName: "jobsClearFinished"
                    variant: "ghost"
                    text: qsTr("Clear finished")
                    enabled: Jobs.count > Jobs.runningCount
                    onClicked: Jobs.clearFinished()
                }
                UiButton {
                    variant: "ghost"
                    iconName: "x"
                    toolTip: qsTr("Close")
                    onClicked: Jobs.popupOpen = false
                }
            }
        }
        Rectangle { width: root.width; height: 1; color: Theme.border }

        ListView {
            id: list
            width: root.width
            height: Math.min(contentHeight, Math.round(320 * Theme.scale))
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: Jobs
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Exports")
            delegate: Item {
                id: job
                required property int index
                required property string title
                required property string detail
                required property string jobState
                width: list.width
                height: Theme.rowHeight + Theme.spaceM
                Accessible.role: Accessible.ListItem
                Accessible.name: job.title
                Accessible.description: job.detail

                TblIcon {
                    id: stateIcon
                    anchors { left: parent.left; leftMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                    source: "qrc:/tb/" + (job.jobState === "done" ? "circle-check" : job.jobState === "failed" ? "alert-triangle" : "download") + ".svg"
                    size: Theme.iconS
                    color: job.jobState === "done" ? Theme.ok : job.jobState === "failed" ? Theme.danger : Theme.textSecondary
                }
                Column {
                    anchors { left: stateIcon.right; leftMargin: Theme.spaceS; right: buttons.left; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                    Text {
                        width: parent.width
                        text: job.title
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontS
                        color: Theme.textPrimary
                    }
                    Text {
                        width: parent.width
                        text: job.detail
                        elide: Text.ElideMiddle
                        font.pixelSize: Theme.fontXs
                        color: job.jobState === "failed" ? Theme.danger : Theme.textSecondary
                    }
                }
                Row {
                    id: buttons
                    anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                    UiButton {
                        visible: job.jobState === "done"
                        variant: "ghost"
                        iconName: "folder-open"
                        toolTip: qsTr("Show in folder")
                        onClicked: Jobs.openFolder(job.index)
                    }
                    UiButton {
                        variant: "ghost"
                        iconName: "x"
                        toolTip: job.jobState === "done" || job.jobState === "failed" ? qsTr("Remove from the list") : qsTr("Stop following")
                        onClicked: Jobs.remove(job.index)
                    }
                }
            }
        }
        Text {
            width: root.width
            padding: Theme.spaceM
            text: qsTr("Saved in %1").arg(Jobs.folder)
            elide: Text.ElideMiddle
            font.pixelSize: Theme.fontXs
            color: Theme.textTertiary
        }
    }
}
