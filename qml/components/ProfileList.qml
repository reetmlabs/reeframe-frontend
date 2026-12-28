// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// The Profiles section of the Live side panel: personal profiles, those
// shared with the site, then layouts across sites, each with its 1 to 9
// key. Click loads; right-click (or the menu key) opens the profile's menu.
Item {
    id: root

    implicitHeight: header.height + list.contentHeight + Theme.spaceS
    // About six rows; the list scrolls past that.
    readonly property real maximumHeight: header.height + Math.round(6.5 * 28 * Theme.scale)

    Rectangle {
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 1
        color: Theme.border
    }

    Item {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top; topMargin: 1 }
        height: Theme.controlHeight + Theme.spaceXs

        Text {
            anchors { left: parent.left; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
            text: qsTr("PROFILES")
            color: Theme.textSecondary
            font.pixelSize: Theme.fontXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.5
        }
        UiButton {
            objectName: "profileListNew"
            anchors { right: parent.right; rightMargin: Theme.spaceXs; verticalCenter: parent.verticalCenter }
            variant: "ghost"
            iconName: "plus"
            toolTip: qsTr("New profile")
            onClicked: LiveLayout.requestCreate()
        }
    }

    ListView {
        id: list
        objectName: "profileList"
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom }
        clip: true
        interactive: contentHeight > height
        model: LiveLayout.profiles
        keyNavigationEnabled: true
        activeFocusOnTab: true
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Profiles")
        // F2 renames, Delete deletes and the menu key opens the menu here.
        readonly property var ownKeys: [Qt.Key_F2, Qt.Key_Delete, Qt.Key_Menu]
        // The current row, with its profileId, shortcut and shared.
        readonly property var currentRow: currentItem

        section.property: "section"
        section.delegate: Text {
            required property string section
            width: list.width
            leftPadding: Theme.spaceS
            topPadding: Theme.spaceXs
            bottomPadding: 2
            text: section.toUpperCase()
            color: Theme.textTertiary
            font.pixelSize: Theme.fontXs
            Accessible.role: Accessible.Heading
            Accessible.name: section
        }

        delegate: AbstractButton {
            id: row
            required property int index
            required property string profileId
            required property string name
            required property string shortcut
            required property bool active
            required property bool dirty
            required property bool mixed
            required property bool shared
            required property string description

            objectName: "profileRow_" + name
            width: list.width
            height: Math.round(28 * Theme.scale)
            hoverEnabled: true
            focusPolicy: Qt.NoFocus
            text: name
            readonly property bool keyFocus: ListView.isCurrentItem && list.activeFocus

            Accessible.role: Accessible.ListItem
            Accessible.name: name
            Accessible.description: description
            Accessible.selected: active
            Accessible.onPressAction: LiveLayout.load(profileId)

            onClicked: {
                list.currentIndex = index
                LiveLayout.load(profileId)
            }

            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: {
                    list.currentIndex = row.index
                    profileMenu.target = row
                    profileMenu.popup()
                }
            }

            background: Rectangle {
                anchors.fill: parent
                anchors.leftMargin: Theme.spaceXs
                anchors.rightMargin: Theme.spaceXs
                radius: Theme.radiusS
                color: row.active ? Theme.bgSelected : row.hovered ? Theme.bgHover : "transparent"
                border.width: row.keyFocus ? 2 : 0
                border.color: Theme.focus
            }

            contentItem: Item {
                TblIcon {
                    id: icon
                    anchors { left: parent.left; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                    source: row.mixed ? "qrc:/tb/stack-2.svg"
                          : row.shared ? "qrc:/tb/users.svg" : "qrc:/tb/layout-grid.svg"
                    size: Theme.iconS
                    color: row.active ? Theme.accent : Theme.textSecondary
                }
                Text {
                    anchors { left: icon.right; leftMargin: Theme.spaceS; right: marks.left
                              rightMargin: Theme.spaceXs; verticalCenter: parent.verticalCenter }
                    text: row.name
                    elide: Text.ElideRight
                    font.pixelSize: Theme.fontS
                    color: row.active ? Theme.textPrimary : Theme.textSecondary
                }
                Row {
                    id: marks
                    anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                    spacing: Theme.spaceXs
                    Rectangle {
                        objectName: "profileDirtyDot"
                        visible: row.dirty
                        anchors.verticalCenter: parent.verticalCenter
                        width: 6
                        height: 6
                        radius: 3
                        color: Theme.accent
                    }
                    Keycap {
                        visible: row.shortcut.length > 0
                        text: row.shortcut
                    }
                }
            }
        }

        Keys.onReturnPressed: if (currentRow) LiveLayout.load(currentRow.profileId)
        Keys.onPressed: (event) => {
            if (!currentRow)
                return
            if (event.key === Qt.Key_F2)
                LiveLayout.requestRename(currentRow.profileId)
            else if (event.key === Qt.Key_Delete)
                LiveLayout.requestDelete(currentRow.profileId)
            else if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && event.modifiers & Qt.ShiftModifier)) {
                profileMenu.target = currentItem
                profileMenu.popup(currentItem, 0, currentItem.height)
            } else
                return
            event.accepted = true
        }
    }

    // One menu for every row; target is the row it was opened on.
    UiMenu {
        id: profileMenu
        objectName: "profileMenu"
        // The row, with its profileId, shortcut and shared.
        property var target: null
        readonly property string profileId: target ? target.profileId : ""

        UiMenuItem {
            text: qsTr("Load")
            iconName: "layout-grid"
            shortcut: profileMenu.target ? profileMenu.target.shortcut : ""
            onTriggered: LiveLayout.load(profileMenu.profileId)
        }
        UiMenuItem {
            text: qsTr("Open in floating window")
            iconName: "app-window"
            enabled: false
            disabledReason: qsTr("Not available in this version")
        }
        UiMenuItem {
            text: qsTr("Rename")
            iconName: "pencil"
            shortcut: "F2"
            onTriggered: LiveLayout.requestRename(profileMenu.profileId)
        }
        UiMenuItem {
            text: qsTr("Duplicate")
            iconName: "copy"
            onTriggered: LiveLayout.duplicate(profileMenu.profileId)
        }
        UiMenuItem {
            readonly property bool shared: profileMenu.target !== null && profileMenu.target.shared
            text: shared ? qsTr("Make personal") : qsTr("Share with site")
            iconName: shared ? "user" : "share"
            onTriggered: shared ? LiveLayout.makePersonal(profileMenu.profileId)
                                : LiveLayout.requestShare(profileMenu.profileId)
        }
        UiMenuSeparator {}
        UiMenuItem {
            text: qsTr("Delete")
            iconName: "trash"
            shortcut: qsTr("Delete")
            danger: true
            onTriggered: LiveLayout.requestDelete(profileMenu.profileId)
        }
    }
}
