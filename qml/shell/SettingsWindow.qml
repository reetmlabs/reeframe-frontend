// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// All settings in one window over the app (Ctrl+,). Esc closes it.
Popup {
    id: root

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - Theme.space3xl * 2 : 900, Theme.scale * 960)
    height: Math.min(parent ? parent.height - Theme.space3xl * 2 : 640, Theme.scale * 680)
    modal: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    onOpened: Shell.modalOpen = true
    onClosed: Shell.modalOpen = false

    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.5) }

    background: Rectangle {
        color: Theme.bgRaised
        border.color: Theme.border
        radius: Theme.radiusM
    }

    contentItem: SettingsView {
        objectName: "settingsView"
        clip: true
    }
}
