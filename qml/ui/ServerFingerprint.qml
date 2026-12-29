// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick

// A server's certificate fingerprint to compare by eye, with what to do
// about it, and Trust while trusting is allowed.
Column {
    id: root

    property string title: ""
    property string text: ""
    property string fingerprint: ""
    property bool canTrust: false
    property bool warning: false

    signal trust()

    spacing: Theme.spaceS

    Row {
        spacing: Theme.spaceS
        TblIcon {
            anchors.verticalCenter: parent.verticalCenter
            source: root.warning ? "qrc:/tb/alert-triangle.svg" : "qrc:/tb/lock.svg"
            size: Theme.iconM
            color: root.warning ? Theme.danger : Theme.textPrimary
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.title
            font.pixelSize: Theme.fontM
            font.weight: Font.DemiBold
            color: Theme.textPrimary
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }
    }

    Text {
        width: parent.width
        text: root.text
        wrapMode: Text.Wrap
        font.pixelSize: Theme.fontS
        color: Theme.textSecondary
        Accessible.role: Accessible.StaticText
        Accessible.name: text
    }

    Rectangle {
        width: parent.width
        height: fingerprintText.implicitHeight + Theme.spaceS * 2
        radius: Theme.radiusS
        color: Theme.bgPanel
        border.width: 1
        border.color: root.warning ? Theme.danger : Theme.border
        TextEdit {
            id: fingerprintText
            objectName: "serverFingerprint"
            x: Theme.spaceS
            y: Theme.spaceS
            width: parent.width - Theme.spaceS * 2
            readOnly: true
            selectByMouse: true
            wrapMode: TextEdit.WrapAnywhere
            text: root.fingerprint
            font.family: "monospace"
            font.pixelSize: Theme.fontS
            color: Theme.textPrimary
            selectionColor: Theme.accent
            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr("Fingerprint %1").arg(root.fingerprint)
        }
    }

    UiButton {
        objectName: "trustServer"
        visible: root.canTrust
        variant: "primary"
        iconName: "shield-check"
        text: qsTr("Trust this server")
        onClicked: root.trust()
    }
}
