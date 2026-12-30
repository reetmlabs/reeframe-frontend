// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// The app's menu: raised surface, items with icon, text and shortcut,
// separators and submenus. Items are UiMenuItem or CommandMenuItem.
Menu {
    id: root

    padding: Theme.spaceXs
    implicitWidth: Math.max(Math.round(220 * Theme.scale), contentItem.implicitWidth + leftPadding + rightPadding)
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontS

    delegate: UiMenuItem {}

    background: Rectangle {
        implicitWidth: Math.round(220 * Theme.scale)
        color: Theme.bgRaised
        border.color: Theme.border
        radius: Theme.radiusM
    }
}
