// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// The app's tooltip: raised surface, one line, shown after a short pause.
ToolTip {
    id: root

    delay: 500
    timeout: -1
    padding: Theme.spaceS
    topPadding: Theme.spaceXs
    bottomPadding: Theme.spaceXs
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontS

    contentItem: Text {
        text: root.text
        font: root.font
        color: Theme.textPrimary
    }

    background: Rectangle {
        color: Theme.bgRaised
        border.color: Theme.border
        radius: Theme.radiusS
    }
}
