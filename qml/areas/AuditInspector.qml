// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "../ui"

// The selected activity log entry in full, and Redact.
ColumnLayout {
    id: root
    objectName: "auditInspector"
    spacing: 0

    Column {
        Layout.fillWidth: true
        Layout.margins: Theme.spaceM
        spacing: 2
        visible: Audit.selectedRow >= 0
        Text {
            width: parent.width
            text: Audit.selectedTitle
            font.pixelSize: Theme.fontL
            font.weight: Font.DemiBold
            color: Theme.textPrimary
            elide: Text.ElideRight
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
        Text {
            width: parent.width
            text: Audit.selectedSubtitle
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
            elide: Text.ElideRight
        }
    }

    GridLayout {
        Layout.fillWidth: true
        Layout.leftMargin: Theme.spaceM
        Layout.rightMargin: Theme.spaceM
        columns: 2
        columnSpacing: Theme.spaceM
        rowSpacing: Theme.spaceXs + 2
        Repeater {
            model: Audit.selectedDetails
            delegate: Text {
                required property var modelData
                required property int index
                Layout.row: index
                Layout.column: 0
                text: modelData.label
                font.pixelSize: Theme.fontS
                color: Theme.textSecondary
            }
        }
        Repeater {
            model: Audit.selectedDetails
            delegate: Text {
                required property var modelData
                required property int index
                Layout.row: index
                Layout.column: 1
                Layout.fillWidth: true
                text: modelData.value
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontS
                color: Theme.textPrimary
                Accessible.role: Accessible.StaticText
                Accessible.name: modelData.label + ": " + modelData.value
            }
        }
    }

    ToolbarButton {
        objectName: "auditRedact"
        Layout.margins: Theme.spaceM
        visible: Audit.selectedRow >= 0
        text: qsTr("Redact entry")
        showText: true
        iconName: "eye-off"
        enabled: Audit.canChangeSettings
        onClicked: Audit.requestRedaction()
    }
    Text {
        Layout.leftMargin: Theme.spaceM
        visible: Audit.selectedRow >= 0 && !Audit.canChangeSettings
        text: Audit.settingsDisabledReason
        font.pixelSize: Theme.fontXs
        color: Theme.textTertiary
    }

    ProNotice {
        objectName: "auditRedactNotice"
        Layout.fillWidth: true
        text: Audit.noticeSource === "redaction" ? Audit.noticeText : ""
        pro: Audit.noticePro
        canLearnMore: Audit.canLearnMore
        onLearnMore: Audit.learnMore()
        onDismissed: Audit.dismissNotice()
    }

    Text {
        Layout.fillWidth: true
        Layout.margins: Theme.spaceM
        visible: Audit.selectedRow < 0
        text: qsTr("Select an entry to see it in full.")
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontS
        color: Theme.textTertiary
    }
    Item { Layout.fillHeight: true }
}
