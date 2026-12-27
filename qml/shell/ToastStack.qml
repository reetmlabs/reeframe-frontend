// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// The toast stack, bottom right above the status bar. What is in it, for
// how long and what the buttons do is Toasts (C++).
Column {
    id: root
    width: Math.round(360 * Theme.scale)
    spacing: Theme.spaceS

    HoverHandler { onHoveredChanged: Toasts.held = hovered }

    Repeater {
        model: Toasts
        Rectangle {
            id: toast
            required property int toastId
            required property string kind
            required property string title
            required property string detail
            required property string actionText
            objectName: "toast_" + toastId
            width: root.width
            height: body.implicitHeight + Theme.spaceM * 2
            radius: Theme.radiusM
            color: Theme.bgRaised
            border.color: toast.kind === "error" ? Theme.danger : Theme.border
            clip: true
            Accessible.role: Accessible.AlertMessage
            Accessible.name: toast.detail.length > 0 ? toast.title + ", " + toast.detail : toast.title

            // An alert's red edge.
            Rectangle {
                visible: toast.kind === "alert"
                width: 3
                height: parent.height
                color: Theme.danger
            }

            Row {
                id: body
                x: Theme.spaceM
                y: Theme.spaceM
                width: parent.width - Theme.spaceM * 2
                spacing: Theme.spaceS
                TblIcon {
                    source: "qrc:/tb/" + (toast.kind === "alert" ? "bell" : toast.kind === "error" ? "alert-triangle" : "info-circle") + ".svg"
                    size: Theme.iconS
                    color: toast.kind === "info" ? Theme.textSecondary : Theme.danger
                }
                Column {
                    width: parent.width - Theme.iconS - closeButton.width - parent.spacing * 2
                    spacing: Theme.spaceXs
                    Text {
                        width: parent.width
                        text: toast.title
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontS
                        font.weight: toast.kind === "alert" ? Font.DemiBold : Font.Normal
                        color: Theme.textPrimary
                    }
                    Text {
                        visible: toast.detail.length > 0
                        width: parent.width
                        text: toast.detail
                        elide: Text.ElideRight
                        font.pixelSize: Theme.fontXs
                        color: Theme.textSecondary
                    }
                    Row {
                        visible: toast.actionText.length > 0
                        spacing: Theme.spaceS
                        UiButton {
                            objectName: "toastAction"
                            variant: toast.kind === "alert" ? "primary" : "secondary"
                            iconName: toast.kind === "alert" ? "player-play" : ""
                            text: toast.actionText
                            onClicked: Toasts.activate(toast.toastId)
                        }
                        UiButton {
                            visible: toast.kind === "alert"
                            variant: "ghost"
                            text: qsTr("Dismiss")
                            onClicked: Toasts.dismiss(toast.toastId)
                        }
                    }
                }
                UiButton {
                    id: closeButton
                    variant: "ghost"
                    iconName: "x"
                    toolTip: qsTr("Close")
                    implicitHeight: Theme.controlHeight - 6
                    onClicked: Toasts.dismiss(toast.toastId)
                }
            }
        }
    }
}
