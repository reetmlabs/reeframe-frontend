// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "../ui"

// How long the server keeps activity log entries. Any value can be sent;
// the server answers what it can't keep.
ColumnLayout {
    id: root
    objectName: "auditRetentionPage"
    spacing: 0

    ProNotice {
        objectName: "auditRetentionNotice"
        Layout.fillWidth: true
        text: Audit.noticeSource === "retention" ? Audit.noticeText : ""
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
            text: qsTr("Retention")
            font.pixelSize: Theme.fontXl
            font.weight: Font.DemiBold
            color: Theme.textPrimary
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        Text {
            Layout.fillWidth: true
            text: Audit.retentionText
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontM
            color: Theme.textSecondary
        }

        RowLayout {
            Layout.topMargin: Theme.spaceM
            spacing: Theme.spaceS
            Text {
                text: qsTr("Keep entries for")
                font.pixelSize: Theme.fontM
                color: Theme.textPrimary
            }
            UiSpinBox {
                id: days
                objectName: "auditRetentionDays"
                from: 1
                to: 3650
                value: Audit.retentionDays
                enabled: Audit.canChangeSettings
                Accessible.name: qsTr("Days to keep entries")
            }
            Text {
                text: qsTr("days")
                font.pixelSize: Theme.fontM
                color: Theme.textSecondary
            }
            ToolbarButton {
                objectName: "auditRetentionSave"
                text: qsTr("Save")
                showText: true
                iconName: "device-floppy"
                enabled: Audit.canChangeSettings && days.value !== Audit.retentionDays
                onClicked: Audit.setRetentionDays(days.value)
            }
        }
        Text {
            visible: !Audit.canChangeSettings
            text: Audit.settingsDisabledReason
            font.pixelSize: Theme.fontS
            color: Theme.textTertiary
        }
    }
    Item { Layout.fillHeight: true }

    // A refused change shows the server's value again.
    Connections {
        target: Audit
        function onSettingsChanged() { days.value = Audit.retentionDays }
    }
}
