// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// A slider in the theme's colours, for opacity, volume and the like. Arrow
// keys step it; Page Up / Page Down step ten times as far.
Slider {
    id: root

    // Spoken and shown after the value, e.g. "%" or " dB".
    property string unit: ""
    property string accessibleName: ""
    readonly property string valueText: Math.round(root.value) + root.unit

    implicitWidth: Math.round(160 * Theme.scale)
    implicitHeight: Theme.controlHeight
    stepSize: 1
    snapMode: Slider.SnapAlways
    focusPolicy: Qt.StrongFocus

    Accessible.role: Accessible.Slider
    Accessible.name: root.accessibleName
    Accessible.description: root.valueText

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_PageUp)
            root.value = Math.min(root.to, root.value + root.stepSize * 10)
        else if (event.key === Qt.Key_PageDown)
            root.value = Math.max(root.from, root.value - root.stepSize * 10)
        else
            return
        root.moved()
        event.accepted = true
    }

    background: Rectangle {
        x: root.leftPadding
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: root.availableWidth
        height: 4
        radius: 2
        color: Theme.border
        Rectangle {
            width: root.visualPosition * parent.width
            height: parent.height
            radius: 2
            color: root.enabled ? Theme.accent : Theme.textDisabled
        }
    }

    handle: Rectangle {
        x: root.leftPadding + root.visualPosition * (root.availableWidth - width)
        y: root.topPadding + root.availableHeight / 2 - height / 2
        width: Math.round(14 * Theme.scale)
        height: width
        radius: width / 2
        color: root.pressed ? Theme.accent : Theme.bgRaised
        border.color: root.activeFocus ? Theme.focus : (root.enabled ? Theme.accent : Theme.textDisabled)
        border.width: root.activeFocus ? 2 : 1.5
    }
}
