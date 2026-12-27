// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

import "../ui"

// One row of the Settings window: title and description on the left, the
// control for its kind on the right. Overlay slots take a third of the
// width each, so the six sit in a 3 by 2 grid.
Column {
    id: row

    required property int index
    required property string key
    required property string kind
    required property string title
    required property string description
    required property var value
    required property var options
    required property var optionTexts
    required property int valueIndex
    required property string sectionTitle
    property real flowWidth: 400

    objectName: "setting_" + key
    width: kind === "slot" ? Math.floor((flowWidth - 2 * Theme.spaceS) / 3) : flowWidth
    spacing: Theme.spaceXs
    Accessible.role: Accessible.ListItem
    Accessible.name: title

    Text {
        visible: row.sectionTitle.length > 0
        topPadding: Theme.spaceS
        text: row.sectionTitle
        font.pixelSize: Theme.fontXs
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        color: Theme.textSecondary
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }

    // A slot: its label above a full-width combo box.
    Text {
        visible: row.kind === "slot"
        text: row.title
        font.pixelSize: Theme.fontXs
        color: Theme.textSecondary
    }
    UiComboBox {
        visible: row.kind === "slot"
        width: row.width
        label: row.title
        model: row.kind === "slot" ? row.options : []
        value: row.value
        onChosen: (v) => Preferences.setValue(row.key, v)
    }

    // The About page's logo.
    Item {
        visible: row.kind === "brand"
        width: row.width
        height: logoLoader.height + Theme.spaceL * 2
        Loader {
            id: logoLoader
            y: Theme.spaceL
            active: row.kind === "brand"
            sourceComponent: BrandLogo { objectName: "aboutLogo" }
        }
    }

    Item {
        visible: row.kind !== "slot" && row.kind !== "brand"
        width: row.width
        height: Math.max(texts.implicitHeight, control.height) + Theme.spaceS * 2

        Column {
            id: texts
            anchors { left: parent.left; right: control.left; rightMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
            spacing: 2
            Text {
                width: parent.width
                text: row.title
                elide: Text.ElideRight
                font.pixelSize: Theme.fontS
                color: Theme.textPrimary
            }
            Text {
                width: parent.width
                visible: text.length > 0
                text: row.description
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontXs
                color: Theme.textSecondary
            }
        }

        Row {
            id: control
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            height: Theme.controlHeight

            UiSwitch {
                visible: row.kind === "switch"
                text: ""
                Accessible.name: row.title
                checked: row.kind === "switch" && row.value === true
                onToggled: Preferences.setValue(row.key, checked)
            }
            UiSegmentedControl {
                visible: row.kind === "choice"
                accessibleName: row.title
                options: row.kind === "choice" ? row.optionTexts : []
                currentIndex: row.valueIndex
                onActivated: (i) => Preferences.choose(row.index, i)
            }
            UiComboBox {
                visible: row.kind === "combo"
                label: row.title
                model: row.kind === "combo" ? row.options : []
                value: row.value
                onChosen: (v) => Preferences.setValue(row.key, v)
            }
            UiTextField {
                visible: row.kind === "text"
                width: Math.round(220 * Theme.scale)
                accessibleName: row.title
                text: row.kind === "text" ? row.value : ""
                onEdited: (t) => Preferences.setValue(row.key, t)
            }
            Row {
                visible: row.kind === "swatch"
                spacing: Theme.spaceXs
                Repeater {
                    model: row.kind === "swatch" ? row.options : []
                    UiButton {
                        required property var modelData
                        required property int index
                        width: Theme.controlHeight
                        toggle: true
                        checked: row.valueIndex === index
                        Accessible.name: modelData.text
                        toolTip: modelData.text
                        onClicked: Preferences.choose(row.index, index)
                        Rectangle {
                            anchors.centerIn: parent
                            width: parent.width - 10
                            height: width
                            radius: Theme.radiusS
                            color: parent.modelData.value
                            border.color: Theme.border
                        }
                    }
                }
            }
            Text {
                visible: row.kind === "info"
                height: parent.height
                verticalAlignment: Text.AlignVCenter
                text: row.kind === "info" ? row.value : ""
                font.pixelSize: Theme.fontS
                color: Theme.textPrimary
                Accessible.role: Accessible.StaticText
                Accessible.name: row.title + ": " + text
            }
            UiButton {
                visible: row.kind === "action"
                objectName: "settingAction_" + row.key
                variant: row.key === "account:signOut" ? "danger" : "secondary"
                text: row.kind === "action" ? row.value : ""
                onClicked: Preferences.activate(row.key)
            }
            Text {
                visible: row.kind === "shortcut"
                height: parent.height
                verticalAlignment: Text.AlignVCenter
                text: row.kind === "shortcut" ? row.value : ""
                font.pixelSize: Theme.fontS
                font.family: "monospace"
                color: Theme.textSecondary
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.border
        }
    }
}
