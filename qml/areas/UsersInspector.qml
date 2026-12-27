// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// The selected user (role, enabled, new password, delete) or, on the Roles
// page, a role and its permissions. Edits are kept in Users until Save.
Item {
    id: root

    component SectionTitle: Text {
        font.pixelSize: Theme.fontXs
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.6
        color: Theme.textSecondary
        topPadding: Theme.spaceM
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }

    // A user
    Column {
        visible: Users.section === "users"
        x: Theme.spaceM
        width: parent.width - Theme.spaceM * 2
        spacing: Theme.spaceS

        Text {
            visible: Users.currentId.length === 0
            topPadding: Theme.spaceM
            width: parent.width
            wrapMode: Text.Wrap
            text: qsTr("Select a user to change their role or password.")
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
        }
        Column {
            visible: Users.currentId.length > 0
            width: parent.width
            spacing: Theme.spaceS
            Text {
                topPadding: Theme.spaceM
                text: Users.currentName
                font.pixelSize: Theme.fontL
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: Users.currentDetail
                font.pixelSize: Theme.fontXs
                color: Theme.textSecondary
            }

            SectionTitle { text: qsTr("Role") }
            UiComboBox {
                objectName: "userRole"
                width: parent.width
                label: qsTr("Role")
                enabled: Users.canManage && !Users.currentIsMe
                model: Users.roleOptions
                value: Users.editRole
                onChosen: (v) => Users.editRole = v
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: Users.roleDescription
                font.pixelSize: Theme.fontXs
                color: Theme.textSecondary
            }

            SectionTitle { text: qsTr("Account") }
            UiSwitch {
                objectName: "userEnabled"
                width: parent.width
                text: qsTr("Enabled")
                enabled: Users.canManage && !Users.currentIsMe
                checked: Users.editEnabled
                onToggled: Users.editEnabled = checked
            }
            Text {
                visible: Users.currentIsMe
                width: parent.width
                wrapMode: Text.Wrap
                text: qsTr("You can't change your own role or disable yourself. Change your password in Settings, Account.")
                font.pixelSize: Theme.fontXs
                color: Theme.textTertiary
            }
            Row {
                spacing: Theme.spaceS
                UiButton {
                    objectName: "userSetPassword"
                    visible: !Users.currentIsMe
                    enabled: Users.canManage
                    iconName: "key"
                    text: qsTr("Set new password")
                    toolTip: Users.manageReason
                    onClicked: Users.dialog = "password"
                }
                UiButton {
                    objectName: "userDelete"
                    visible: !Users.currentIsMe
                    enabled: Users.canManage
                    variant: "danger"
                    iconName: "trash"
                    text: qsTr("Delete")
                    toolTip: Users.manageReason
                    onClicked: Users.dialog = "delete"
                }
            }
            Row {
                visible: Users.dirty
                topPadding: Theme.spaceM
                spacing: Theme.spaceS
                UiButton { objectName: "userRevert"; text: qsTr("Cancel"); onClicked: Users.revert() }
                UiButton { objectName: "userSave"; variant: "primary"; text: qsTr("Save"); onClicked: Users.save() }
            }
        }
    }

    // A role
    Column {
        visible: Users.section === "roles"
        x: Theme.spaceM
        width: parent.width - Theme.spaceM * 2
        spacing: Theme.spaceS
        SectionTitle { text: qsTr("Role") }
        UiComboBox {
            objectName: "inspectRole"
            width: parent.width
            label: qsTr("Role")
            model: Users.roleOptions
            value: Users.currentRoleId
            onChosen: (v) => Users.selectRole(v)
        }
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: Users.currentRoleText
            font.pixelSize: Theme.fontXs
            color: Theme.textSecondary
        }
        SectionTitle { text: qsTr("May") }
        Repeater {
            model: Users.currentRolePermissions
            Text {
                required property string modelData
                text: "✓  " + modelData
                font.pixelSize: Theme.fontS
                color: Theme.textPrimary
            }
        }
    }
}
