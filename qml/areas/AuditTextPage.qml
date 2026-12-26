// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "../ui"

// A short Audit page: what it is for, one action, and the server's answer.
ColumnLayout {
    id: root
    spacing: 0

    property string title: ""
    property string message: ""
    property string noticeSource: ""
    property string actionText: ""
    signal action()

    ProNotice {
        Layout.fillWidth: true
        text: Audit.noticeSource === root.noticeSource ? Audit.noticeText : ""
        pro: Audit.noticePro
        canLearnMore: Audit.canLearnMore
        onLearnMore: Audit.learnMore()
        onDismissed: Audit.dismissNotice()
    }

    ColumnLayout {
        Layout.margins: Theme.spaceXl
        Layout.maximumWidth: 640 * Theme.scale
        spacing: Theme.spaceS
        Text {
            text: root.title
            font.pixelSize: Theme.fontXl
            font.weight: Font.DemiBold
            color: Theme.textPrimary
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        Text {
            Layout.fillWidth: true
            text: root.message
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontM
            color: Theme.textSecondary
        }
        ToolbarButton {
            Layout.topMargin: Theme.spaceS
            visible: root.actionText.length > 0
            text: root.actionText
            showText: true
            iconName: "refresh"
            onClicked: root.action()
        }
    }
    Item { Layout.fillHeight: true }
}
