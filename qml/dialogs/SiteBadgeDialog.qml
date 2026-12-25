// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// Edits a site's badge: its short code and colour. The draft, its check and
// saving live in SiteBadgeEdit.
Popup {
    id: root
    objectName: "siteBadgeDialog"

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(Theme.scale * 400, parent ? parent.width - Theme.spaceXl * 2 : 400)
    padding: 0
    closePolicy: Popup.CloseOnEscape
    visible: SiteBadgeEdit.isOpen
    onClosed: SiteBadgeEdit.close()
    onOpened: codeField.forceActiveFocus()

    background: Rectangle {
        color: Theme.surfaceCard
        border.color: Theme.border
        radius: Theme.radiusM
    }

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.5)
    }

    contentItem: Column {
        padding: Theme.spaceXl
        spacing: Theme.spaceM

        Row {
            spacing: Theme.spaceS
            SiteBadge {
                objectName: "siteBadgePreview"
                anchors.verticalCenter: parent.verticalCenter
                code: SiteBadgeEdit.code
                swatch: SiteBadgeEdit.color
                size: 24
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Badge for %1").arg(SiteBadgeEdit.siteName)
                Accessible.role: Accessible.Heading
                Accessible.name: text
                font.pixelSize: Theme.fontL
                font.weight: Font.Medium
                color: Theme.textPrimary
            }
        }

        Text {
            width: root.width - Theme.spaceXl * 2
            text: qsTr("Tiles, the camera list and search show it to tell sites apart.")
            wrapMode: Text.Wrap
            font.pixelSize: Theme.fontS
            color: Theme.textSecondary
        }

        TextField {
            id: codeField
            objectName: "siteBadgeCodeField"
            width: Theme.scale * 120
            height: 32
            text: SiteBadgeEdit.code
            maximumLength: 3
            placeholderText: qsTr("Short code")
            Accessible.name: qsTr("Short code")
            color: Theme.textPrimary
            placeholderTextColor: Theme.textDisabled
            font.pixelSize: Theme.fontS
            font.capitalization: Font.AllUppercase
            leftPadding: Theme.spaceS
            selectionColor: Theme.accent
            onTextEdited: SiteBadgeEdit.code = text
            Keys.onReturnPressed: SiteBadgeEdit.save()
            background: Rectangle {
                color: Theme.surface
                border.color: SiteBadgeEdit.errorText.length > 0 ? Theme.danger
                            : codeField.activeFocus ? Theme.accent : Theme.border
                radius: Theme.radiusS
            }
        }

        Text {
            objectName: "siteBadgeError"
            visible: text.length > 0
            text: SiteBadgeEdit.errorText
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
            font.pixelSize: Theme.fontXs
            color: Theme.danger
        }

        Row {
            spacing: Theme.spaceS
            Accessible.role: Accessible.Grouping
            Accessible.name: qsTr("Colour")

            Repeater {
                model: SiteBadgeEdit.swatches

                delegate: AbstractButton {
                    id: swatch
                    required property var modelData
                    objectName: "siteBadgeSwatch_" + swatch.modelData.name
                    width: Theme.scale * 28
                    height: width
                    checkable: true
                    checked: swatch.modelData.selected
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: swatch.modelData.name
                    Accessible.checked: swatch.checked
                    focusPolicy: Qt.TabFocus
                    onClicked: SiteBadgeEdit.color = swatch.modelData.color
                    background: Rectangle {
                        radius: 3
                        color: swatch.modelData.color
                        border.width: swatch.checked || swatch.visualFocus ? 2 : 1
                        border.color: swatch.checked || swatch.visualFocus ? Theme.focus : Theme.border
                    }
                }
            }
        }

        Item {
            width: root.width - Theme.spaceXl * 2
            height: Theme.controlHeight

            ToolbarButton {
                objectName: "siteBadgeDefault"
                anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                text: qsTr("Use default")
                showText: true
                iconSize: 0
                onClicked: SiteBadgeEdit.useDefault()
            }

            Row {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: Theme.spaceS
                ToolbarButton {
                    objectName: "siteBadgeCancel"
                    text: qsTr("Cancel")
                    showText: true
                    iconSize: 0
                    onClicked: SiteBadgeEdit.close()
                }
                ToolbarButton {
                    objectName: "siteBadgeSave"
                    text: qsTr("Save")
                    showText: true
                    iconSize: 0
                    enabled: SiteBadgeEdit.canSave
                    onClicked: SiteBadgeEdit.save()
                }
            }
        }
    }
}
