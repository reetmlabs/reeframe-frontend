// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "../ui"

// System health of the active site: status cards, the site's server, this
// app, and the server log. Polling, severity and the log are Health (C++).
AreaLayout {
    id: root

    toolbar: Component {
        Row {
            spacing: Theme.spaceXs
            ToolbarButton {
                objectName: "healthRefresh"
                iconName: "refresh"
                text: qsTr("Refresh")
                onClicked: Health.refresh()
            }
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.spaceXs
                leftPadding: Theme.spaceS
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 8; height: 8; radius: 4
                    color: Health.statusTone === "ok" ? Theme.ok : Health.statusTone === "danger" ? Theme.danger : Theme.textTertiary
                }
                Text {
                    objectName: "healthStatus"
                    text: Health.statusText
                    font.pixelSize: Theme.fontS
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                    Accessible.role: Accessible.StaticText
                    Accessible.name: qsTr("Status: %1").arg(text)
                }
                Text {
                    text: Health.summaryText
                    font.pixelSize: Theme.fontS
                    color: Theme.textSecondary
                }
            }
        }
    }

    side: Component {
        SectionList {
            area: "health"
            title: qsTr("System health")
            sections: Health.sections
        }
    }

    inspector: Component {
        Item {
            Column {
                x: Theme.spaceM
                width: parent.width - Theme.spaceM * 2
                spacing: Theme.spaceS
                Text {
                    topPadding: Theme.spaceM
                    text: Health.detail.title || ""
                    font.pixelSize: Theme.fontL
                    font.weight: Font.DemiBold
                    color: Theme.textPrimary
                    Accessible.role: Accessible.Heading
                    Accessible.name: text
                }
                Text {
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: Health.detail.subtitle || ""
                    font.pixelSize: Theme.fontXs
                    color: Theme.textSecondary
                }
                Repeater {
                    model: Health.detail.rows || []
                    Item {
                        id: detailRow
                        required property var modelData
                        width: parent.width
                        height: Math.max(label.implicitHeight, value.implicitHeight) + 4
                        Accessible.role: Accessible.StaticText
                        Accessible.name: modelData.label + ": " + modelData.value
                        Text {
                            id: label
                            width: parent.width * 0.4
                            text: detailRow.modelData.label
                            elide: Text.ElideRight
                            font.pixelSize: Theme.fontS
                            color: Theme.textSecondary
                        }
                        Text {
                            id: value
                            x: parent.width * 0.42
                            width: parent.width * 0.58
                            wrapMode: Text.Wrap
                            text: detailRow.modelData.value
                            font.pixelSize: Theme.fontS
                            color: detailRow.modelData.tone === "danger" ? Theme.danger
                                 : detailRow.modelData.tone === "warning" ? Theme.warning : Theme.textPrimary
                        }
                    }
                }
                Text {
                    visible: text.length > 0
                    topPadding: Theme.spaceM
                    text: (Health.detail.advice || "").length > 0 ? qsTr("What to do") : ""
                    font.pixelSize: Theme.fontXs
                    font.weight: Font.DemiBold
                    font.capitalization: Font.AllUppercase
                    color: Theme.textSecondary
                }
                Text {
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: Health.detail.advice || ""
                    font.pixelSize: Theme.fontS
                    color: Theme.textPrimary
                }
            }
        }
    }

    // Cards
    Flickable {
        visible: Health.section !== "logs"
        anchors.fill: parent
        contentHeight: cardGrid.height + Theme.spaceL * 2
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        Grid {
            id: cardGrid
            x: Theme.spaceM
            y: Theme.spaceM
            readonly property real cellWidth: (width - (columns - 1) * spacing) / columns
            width: parent.width - Theme.spaceM * 2
            columns: Math.max(1, Math.min(3, Math.floor(width / (260 * Theme.scale))))
            spacing: Theme.spaceM
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Health")
            Repeater {
                model: Health.section === "servers" ? Health.serverCards
                     : Health.section === "app" ? Health.appCards : Health.cards
                HealthCard { width: cardGrid.cellWidth }
            }
        }
        Text {
            visible: Health.section === "overview" && Health.cards.length === 0
            x: Theme.spaceL
            y: Theme.spaceL
            text: Health.errorText.length > 0 ? Health.errorText : qsTr("Loading")
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
        }
    }

    // Server log
    ColumnLayout {
        visible: Health.section === "logs"
        anchors.fill: parent
        anchors.margins: Theme.spaceS
        spacing: Theme.spaceS
        Row {
            spacing: Theme.spaceS
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Server log")
                font.pixelSize: Theme.fontS
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }
            UiSegmentedControl {
                objectName: "logLevel"
                accessibleName: qsTr("Log level")
                options: [qsTr("Info and up"), qsTr("Warnings and errors"), qsTr("Errors")]
                currentIndex: Health.logLevel === "warn" ? 1 : Health.logLevel === "error" ? 2 : 0
                onActivated: (i) => Health.logLevel = ["info", "warn", "error"][i]
            }
            SearchBar {
                objectName: "logSearch"
                width: 220 * Theme.scale
                height: Theme.controlHeight
                leftPadding: Theme.spaceXl + Theme.spaceXs
                placeholderText: qsTr("Search log")
                Accessible.name: qsTr("Search log")
                text: Health.logQuery
                onTextEdited: Health.logQuery = text
            }
            UiButton {
                objectName: "logFollow"
                toggle: true
                checked: Health.follow
                iconName: Health.follow ? "player-pause" : "player-play"
                text: qsTr("Follow")
                onClicked: Health.follow = !Health.follow
            }
            UiButton { objectName: "logCopy"; variant: "ghost"; iconName: "copy"; toolTip: qsTr("Copy the lines shown"); onClicked: Health.copyLog() }
            UiButton { objectName: "logSave"; variant: "ghost"; iconName: "download"; toolTip: qsTr("Save the lines shown to Downloads"); onClicked: Health.saveLog() }
        }
        UiTable {
            objectName: "logTable"
            Layout.fillWidth: true
            Layout.fillHeight: true
            accessibleName: qsTr("Server log")
            source: Health.logs
            emptyText: Health.logEmptyText
            columns: [
                { role: "timeText", title: qsTr("Time"), width: 90 },
                { role: "levelText", title: qsTr("Level"), width: 70, toneRole: "levelTone" },
                { role: "target", title: qsTr("Module"), width: 180 },
                { role: "message", title: qsTr("Message"), width: 520 }
            ]
            onSelectedRowsChanged: (rows) => Health.selectLog(rows.length === 1 ? rows[0] : -1)
            onActivated: Shell.inspectorVisible = true
        }
    }
}
