// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick

// The icon column on the left: the areas for watching on top, a divider,
// the setup areas, and Settings at the bottom.
Rectangle {
    id: root

    color: Theme.bgApp
    implicitWidth: Theme.railWidth

    Accessible.role: Accessible.PageTabList
    Accessible.name: qsTr("Areas")

    // The areas scroll above Settings when the window is too low for all of
    // them, rather than running into Settings and the status bar.
    Flickable {
        id: areaList
        objectName: "railAreas"
        anchors { top: parent.top; topMargin: Theme.spaceXs; left: parent.left; right: parent.right
                  bottom: settingsButton.top; bottomMargin: Theme.spaceXs }
        clip: true
        contentHeight: areaColumn.height
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: areaColumn
            width: areaList.width
            spacing: 0

            Repeater {
                model: Shell.areas

                delegate: Column {
                    id: entry
                    required property var modelData
                    required property int index
                    width: parent.width

                    Rectangle {
                        visible: entry.modelData.dividerBefore
                        width: Theme.iconL + Theme.spaceS
                        height: 1
                        color: Theme.border
                        anchors.horizontalCenter: parent.horizontalCenter
                    }

                    Item { width: 1; height: Theme.spaceXs; visible: entry.modelData.dividerBefore }

                    RailButton {
                        objectName: "railButton_" + entry.modelData.areaId
                        width: parent.width
                        text: entry.modelData.title
                        iconName: entry.modelData.icon
                        shortcut: entry.modelData.shortcut
                        current: Shell.currentArea === entry.modelData.areaId
                        badge: entry.modelData.areaId === "events" ? Alerts.count : 0
                        onClicked: Shell.currentArea = entry.modelData.areaId
                    }
                }
            }
        }
    }

    CommandAction { id: settingsCommand; commandId: "settings.open" }

    RailButton {
        id: settingsButton
        objectName: "railButton_settings"
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: Theme.spaceS }
        text: qsTr("Settings")
        iconName: "settings"
        Accessible.role: Accessible.Button
        shortcut: settingsCommand.shortcut
        onClicked: settingsCommand.trigger()
    }
}
