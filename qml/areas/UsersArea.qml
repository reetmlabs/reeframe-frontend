// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "../ui"

// Users and roles of the active site: the users table, the built-in roles
// and what each may do, and the sign-in and directory pages. Data, rules
// and dialogs are Users (C++).
AreaLayout {
    id: root

    CommandAction { id: addCommand; commandId: "item.add" }

    toolbar: Component {
        Row {
            spacing: Theme.spaceXs
            ToolbarButton {
                objectName: "usersAdd"
                visible: Users.section === "users" || Users.section === "roles"
                command: addCommand
                text: Users.addText
                showText: true
            }
            SearchBar {
                id: filterField
                objectName: "usersFilter"
                visible: Users.section === "users"
                width: 220 * Theme.scale
                height: Theme.controlHeight
                leftPadding: Theme.spaceXl + Theme.spaceXs
                placeholderText: qsTr("Filter users")
                Accessible.name: qsTr("Filter users")
                text: Users.query
                onTextEdited: Users.query = text
                FocusOnSignal { source: Users; signal: "filterFocusRequested"; target: filterField }
            }
        }
    }

    side: Component {
        SectionList {
            area: "users"
            title: qsTr("Users and roles")
            sections: Users.sections
        }
    }

    inspector: Component {
        UsersInspector {}
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        UiBanner {
            Layout.fillWidth: true
            visible: Users.section === "users" || Users.section === "roles"
            kind: "info"
            closable: false
            text: Users.section === "roles" ? qsTr("The four built-in roles can't be changed. Add a role to choose its permissions yourself.")
                                            : Users.scopeText
        }
        ProNotice {
            Layout.fillWidth: true
            text: Users.noticeText
            pro: Users.noticePro
            canLearnMore: Users.canLearnMore
            onLearnMore: Users.learnMore()
            onDismissed: Users.dismissNotice()
        }

        UiTable {
            objectName: "usersTable"
            visible: Users.section === "users"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Theme.spaceS
            accessibleName: qsTr("Users")
            source: Users.users
            emptyText: Users.emptyText
            columns: [
                { role: "username", title: qsTr("Username"), width: 200 },
                { role: "roleText", title: qsTr("Role"), width: 140 },
                { role: "statusText", title: qsTr("Status"), width: 120, toneRole: "statusTone" },
                { role: "createdText", title: qsTr("Created"), width: 140 }
            ]
            onSelectedRowsChanged: (rows) => Users.selectUser(rows.length === 1 ? rows[0] : -1)
            onActivated: Shell.inspectorVisible = true
        }

        UiTable {
            objectName: "rolesTable"
            visible: Users.section === "roles"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Theme.spaceS
            accessibleName: qsTr("Permissions of each role")
            source: Users.matrix
            columns: Users.matrixColumns
        }

        ColumnLayout {
            visible: Users.pageText.title !== undefined
            Layout.margins: Theme.spaceXl
            Layout.maximumWidth: 640 * Theme.scale
            Layout.fillHeight: true
            spacing: Theme.spaceS
            Text {
                objectName: "usersPageTitle"
                text: Users.pageText.title || ""
                font.pixelSize: Theme.fontXl
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            Text {
                Layout.fillWidth: true
                text: Users.pageText.message || ""
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontS
                color: Theme.textSecondary
            }
            Item { Layout.fillHeight: true }
        }
    }

    // Dialogs
    UiDialog {
        objectName: "addUserDialog"
        title: qsTr("Add user")
        iconName: "user-plus"
        visible: Users.dialog === "add"
        onClosed: Users.dialog = ""
        onOpened: { newName.text = ""; newPassword.text = ""; newAgain.text = ""; newRole.value = "viewer"; newName.field.forceActiveFocus() }
        Column {
            width: parent.width
            spacing: Theme.spaceS
            UiTextField { id: newName; objectName: "newUserName"; width: parent.width; label: qsTr("Username") }
            UiComboBox { id: newRole; objectName: "newUserRole"; width: parent.width; label: qsTr("Role"); model: Users.roleOptions; value: "viewer"; onChosen: (v) => value = v }
            UiTextField { id: newPassword; objectName: "newUserPassword"; width: parent.width; label: qsTr("Password"); secret: true; placeholderText: qsTr("At least 8 characters") }
            UiTextField {
                id: newAgain
                objectName: "newUserAgain"
                width: parent.width
                label: qsTr("Password again")
                secret: true
                errorText: Users.dialogError
                onAccepted: Users.createUser(newName.text, newPassword.text, newAgain.text, newRole.value)
            }
        }
        buttons: [
            UiButton { text: qsTr("Cancel"); onClicked: Users.dialog = "" },
            UiButton {
                objectName: "addUserSave"
                variant: "primary"
                text: qsTr("Add user")
                enabled: !Users.busy
                onClicked: Users.createUser(newName.text, newPassword.text, newAgain.text, newRole.value)
            }
        ]
    }

    UiDialog {
        objectName: "setPasswordDialog"
        title: qsTr("Set a new password for %1").arg(Users.currentName)
        iconName: "key"
        visible: Users.dialog === "password"
        onClosed: Users.dialog = ""
        onOpened: { setPassword.text = ""; setAgain.text = ""; setPassword.field.forceActiveFocus() }
        Column {
            width: parent.width
            spacing: Theme.spaceS
            UiTextField { id: setPassword; objectName: "setPassword"; width: parent.width; label: qsTr("New password"); secret: true; placeholderText: qsTr("At least 8 characters") }
            UiTextField {
                id: setAgain
                objectName: "setPasswordAgain"
                width: parent.width
                label: qsTr("New password again")
                secret: true
                errorText: Users.dialogError
                onAccepted: Users.setPassword(setPassword.text, setAgain.text)
            }
        }
        buttons: [
            UiButton { text: qsTr("Cancel"); onClicked: Users.dialog = "" },
            UiButton {
                objectName: "setPasswordSave"
                variant: "primary"
                text: qsTr("Set password")
                enabled: !Users.busy
                onClicked: Users.setPassword(setPassword.text, setAgain.text)
            }
        ]
    }

    UiDialog {
        objectName: "deleteUserDialog"
        title: qsTr("Delete user")
        iconName: "trash"
        visible: Users.dialog === "delete"
        onClosed: Users.dialog = ""
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: Users.deleteQuestion
            font.pixelSize: Theme.fontS
            color: Theme.textPrimary
        }
        buttons: [
            UiButton { text: qsTr("Cancel"); onClicked: Users.dialog = "" },
            UiButton {
                objectName: "deleteUserConfirm"
                variant: "danger"
                text: qsTr("Delete")
                enabled: !Users.busy
                onClicked: Users.confirmDelete()
            }
        ]
    }
}
