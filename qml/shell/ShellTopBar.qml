// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// The bar across the top: logo, site picker, the open area's name and
// toolbar, global search, the side panel and inspector switches, and the
// account menu.
Rectangle {
    id: root

    property Component toolbar: null
    signal signInRequested()

    implicitHeight: Theme.topBarHeight
    color: Theme.bgPanel

    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 1
        color: Theme.border
    }

    /* ----- Logo, in line with the icon column ----- */
    Item {
        id: brand
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: Theme.railWidth

        Rectangle {
            anchors.centerIn: parent
            width: Theme.iconL + 2
            height: width
            radius: Theme.radiusM
            color: Theme.accentFill
            Accessible.role: Accessible.Graphic
            Accessible.name: "Reeframe"

            Rectangle {
                anchors.centerIn: parent
                width: parent.width * 0.5
                height: parent.height * 0.42
                radius: 2
                color: "transparent"
                border.width: 2
                border.color: Theme.textOnAccent
            }
        }
    }

    Row {
        id: left
        anchors { left: brand.right; top: parent.top; bottom: parent.bottom; bottomMargin: 1 }
        spacing: Theme.spaceXs

        /* ----- Site picker ----- */
        ComboBox {
            id: siteSelector
            objectName: "siteSelector"
            Accessible.name: qsTr("Site")
            visible: SiteManager.count > 0
            model: SiteManager
            textRole: "siteName"
            implicitWidth: Math.max(Theme.scale * 150, siteLabel.implicitWidth + Theme.space2xl + Theme.spaceL)
            height: Theme.controlHeight
            currentIndex: SiteManager.activeSiteIndex
            anchors.verticalCenter: parent.verticalCenter
            font.pixelSize: Theme.fontM

            onActivated: SiteManager.activeSiteIndex = currentIndex

            background: Rectangle {
                radius: Theme.radiusS
                color: siteSelector.pressed || siteSelector.hovered ? Theme.bgHover : "transparent"
                border.width: siteSelector.visualFocus ? 2 : 0
                border.color: Theme.focus
            }

            contentItem: Row {
                leftPadding: Theme.spaceS
                spacing: Theme.spaceS
                TblIcon {
                    source: "qrc:/tb/world.svg"
                    size: Theme.iconS
                    color: Theme.textSecondary
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    id: siteLabel
                    text: siteSelector.displayText
                    font.pixelSize: Theme.fontM
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                    anchors.verticalCenter: parent.verticalCenter
                }
                StatusDot {
                    status: SiteManager.activeSiteStatus
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            indicator: TblIcon {
                x: siteSelector.width - width - Theme.spaceS
                anchors.verticalCenter: parent.verticalCenter
                source: "qrc:/tb/chevron-down.svg"
                size: Theme.iconS - 2
                color: Theme.textSecondary
            }

            delegate: ItemDelegate {
                id: siteItem
                required property int index
                required property string siteName
                required property int siteWorstStatus
                width: siteSelector.popup.width
                height: Theme.rowHeight
                highlighted: siteSelector.highlightedIndex === siteItem.index
                padding: 0
                text: siteItem.siteName
                Accessible.name: siteItem.siteName

                contentItem: Row {
                    leftPadding: Theme.spaceS
                    spacing: Theme.spaceS
                    StatusDot {
                        status: siteItem.siteWorstStatus
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        text: siteItem.siteName
                        font.pixelSize: Theme.fontM
                        color: Theme.textPrimary
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                background: Rectangle {
                    radius: Theme.radiusS
                    color: siteItem.highlighted ? Theme.bgHover : "transparent"
                }
            }

            popup: Popup {
                y: siteSelector.height + 2
                width: Math.max(siteSelector.width, Theme.scale * 220)
                padding: Theme.spaceXs
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                background: Rectangle {
                    color: Theme.bgRaised
                    border.color: Theme.border
                    radius: Theme.radiusM
                }

                contentItem: ListView {
                    clip: true
                    implicitHeight: contentHeight
                    model: siteSelector.delegateModel
                    currentIndex: siteSelector.highlightedIndex
                }
            }
        }

        Text {
            visible: SiteManager.count === 0
            text: qsTr("No site")
            font.pixelSize: Theme.fontM
            color: Theme.textSecondary
            anchors.verticalCenter: parent.verticalCenter
            leftPadding: Theme.spaceS
        }

        Rectangle {
            width: 1
            height: Theme.iconL
            color: Theme.border
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            objectName: "areaTitle"
            text: Shell.currentAreaTitle
            font.pixelSize: Theme.fontM
            font.weight: Font.DemiBold
            color: Theme.textPrimary
            anchors.verticalCenter: parent.verticalCenter
            leftPadding: Theme.spaceXs
            rightPadding: Theme.spaceS
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }

        Loader {
            anchors.verticalCenter: parent.verticalCenter
            sourceComponent: root.toolbar
        }
    }

    /* ----- Right: search, panel switches, account ----- */
    CommandAction { id: searchCommand; commandId: "search.open" }
    CommandAction { id: sidePanelCommand; commandId: "view.sidePanel" }
    CommandAction { id: inspectorCommand; commandId: "view.inspector" }

    Row {
        id: right
        anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
        spacing: Theme.spaceXs

        AbstractButton {
            id: searchField
            objectName: "globalSearchField"
            width: Theme.scale * 280
            height: Theme.controlHeight
            hoverEnabled: true
            focusPolicy: Qt.TabFocus
            text: qsTr("Search everything")
            Accessible.role: Accessible.Button
            Accessible.name: text
            Accessible.description: searchCommand.toolTip
            onClicked: searchCommand.trigger()

            background: Rectangle {
                radius: Theme.radiusS
                color: Theme.bgWork
                border.width: searchField.visualFocus ? 2 : 1
                border.color: searchField.visualFocus ? Theme.focus
                            : searchField.hovered ? Theme.borderStrong : Theme.border
            }

            contentItem: Item {
                TblIcon {
                    id: searchIcon
                    anchors { left: parent.left; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                    source: "qrc:/tb/search.svg"
                    size: Theme.iconS
                    color: Theme.textTertiary
                }
                Text {
                    anchors { left: searchIcon.right; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                    text: searchField.text
                    font.pixelSize: Theme.fontM
                    color: Theme.textTertiary
                }
                // Two quick presses of Shift.
                Rectangle {
                    anchors { right: parent.right; rightMargin: Theme.spaceXs + 2; verticalCenter: parent.verticalCenter }
                    width: shiftKeys.implicitWidth + Theme.spaceXs * 2
                    height: Theme.iconS + 2
                    radius: Theme.radiusS - 1
                    color: "transparent"
                    border.color: Theme.borderStrong
                    Row {
                        id: shiftKeys
                        anchors.centerIn: parent
                        Repeater {
                            model: 2
                            TblIcon { source: "qrc:/tb/arrow-big-up.svg"; size: Theme.iconS - 4; color: Theme.textTertiary }
                        }
                    }
                }
            }
        }

        ToolbarButton { command: sidePanelCommand; anchors.verticalCenter: parent.verticalCenter }
        ToolbarButton { command: inspectorCommand; anchors.verticalCenter: parent.verticalCenter }

        AccountMenu {
            anchors.verticalCenter: parent.verticalCenter
            onSignInRequested: root.signInRequested()
        }
    }
}
