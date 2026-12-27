// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// One System health card: title, value with its severity colour, a detail
// line and the values seen since the area opened. Clicking selects it for
// the inspector.
AbstractButton {
    id: root

    required property var modelData
    readonly property color toneColor: modelData.tone === "danger" ? Theme.danger
                                     : modelData.tone === "warning" ? Theme.warning
                                     : modelData.tone === "muted" ? Theme.textTertiary : Theme.textPrimary
    readonly property color lineColor: modelData.tone === "danger" ? Theme.danger
                                     : modelData.tone === "warning" ? Theme.warning : Theme.accent

    objectName: "healthCard_" + modelData.cardId
    height: Math.round(150 * Theme.scale)
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    checked: Health.currentCard === modelData.cardId
    Accessible.role: Accessible.Button
    Accessible.name: modelData.title + ": " + modelData.value
    Accessible.description: modelData.detail
    onClicked: { Health.currentCard = modelData.cardId; Shell.inspectorVisible = true }

    background: Rectangle {
        radius: Theme.radiusM
        color: root.hovered ? Theme.bgHover : Theme.bgPanel
        border.width: root.visualFocus ? 2 : 1
        border.color: root.visualFocus ? Theme.focus
                    : root.modelData.tone === "danger" ? Theme.danger
                    : root.modelData.tone === "warning" ? Theme.warning
                    : root.checked ? Theme.accent : Theme.border
    }

    contentItem: Item {
        Column {
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.spaceM }
            spacing: 2
            Row {
                spacing: Theme.spaceXs
                TblIcon { source: "qrc:/tb/" + root.modelData.icon + ".svg"; size: Theme.iconS; color: Theme.textSecondary; anchors.verticalCenter: parent.verticalCenter }
                Text {
                    text: root.modelData.title
                    font.pixelSize: Theme.fontXs
                    font.weight: Font.DemiBold
                    font.capitalization: Font.AllUppercase
                    font.letterSpacing: 0.6
                    color: Theme.textSecondary
                }
            }
            Text {
                text: root.modelData.value
                font.pixelSize: Theme.fontXl
                font.weight: Font.DemiBold
                font.features: { "tnum": 1 }
                color: root.toneColor
            }
            Text {
                width: parent.width
                text: root.modelData.detail
                elide: Text.ElideRight
                maximumLineCount: 2
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontXs
                color: Theme.textSecondary
            }
        }
        Sparkline {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: Theme.spaceM }
            height: Math.round(36 * Theme.scale)
            visible: root.modelData.points.length > 1
            values: root.modelData.points
            color: root.lineColor
            fillColor: Qt.rgba(root.lineColor.r, root.lineColor.g, root.lineColor.b, 0.15)
        }
    }
}
