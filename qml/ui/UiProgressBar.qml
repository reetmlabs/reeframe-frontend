// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// Progress of a job such as an export. Indeterminate shows still stripes:
// nothing moves, so it costs nothing while it waits.
ProgressBar {
    id: root

    property string accessibleName: ""
    // Spoken as "45 %", or "Working" when indeterminate.
    readonly property string valueText: root.indeterminate ? qsTr("Working")
                                                           : qsTr("%1 %").arg(Math.round(root.position * 100))

    implicitWidth: Math.round(200 * Theme.scale)
    implicitHeight: 6

    Accessible.role: Accessible.ProgressBar
    Accessible.name: root.accessibleName
    Accessible.description: root.valueText

    background: Rectangle {
        radius: height / 2
        color: Theme.border
    }

    contentItem: Item {
        clip: true
        Rectangle {
            visible: !root.indeterminate
            width: root.visualPosition * parent.width
            height: parent.height
            radius: height / 2
            color: Theme.accent
        }
        Row {
            visible: root.indeterminate
            spacing: 6
            Repeater {
                model: Math.ceil(root.width / 12) + 1
                Rectangle {
                    width: 6
                    height: root.height
                    color: Theme.accent
                    opacity: 0.55
                }
            }
        }
    }
}
