// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// The horizontal Reeframe logo in the current theme's colors. Below 32 px
// high it uses the small cut, whose thicker lines stay sharp. The logo needs
// a free margin about a third of its height on every side.
Image {
    height: Math.round(36 * Theme.scale)
    width: Math.round(height * sourceAspect)
    readonly property real sourceAspect: 1086.33 / 177
    sourceSize: Qt.size(width, height)
    source: height < 32 ? Theme.logoHorizontalSmall : Theme.logoHorizontal
    fillMode: Image.PreserveAspectFit
    Accessible.role: Accessible.Graphic
    Accessible.name: "Reeframe"
}
