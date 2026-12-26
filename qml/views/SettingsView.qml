// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

Item {
    id: root

    // Which tab is open, kept by the view model.
    property alias currentTab: vm.currentTab

    SettingsViewModel {
        id: vm
        prefs: OverlayPrefs
    }

    readonly property var slotOptions: [
        { value: "none", label: qsTr("None") },
        { value: "timestamp", label: qsTr("Timestamp") },
        { value: "location", label: qsTr("Location") },
        { value: "custom", label: qsTr("Custom text") }
    ]

    readonly property var fontOptions: [
        { value: 10, label: qsTr("Small (10)") },
        { value: 12, label: qsTr("Medium (12)") },
        { value: 14, label: qsTr("Large (14)") }
    ]

    readonly property var colorPresets: ["#ffffff", "#cccccc", "#ffee55", "#44ddff"]

    component SettingCombo: ComboBox {
        id: combo

        property var boundValue
        property var options: []

        signal valueSelected(var value)

        width: 160
        height: 32
        model: options
        textRole: "label"
        valueRole: "value"

        onBoundValueChanged: currentIndex = indexOfValue(boundValue)
        Component.onCompleted: currentIndex = indexOfValue(boundValue)
        onActivated: combo.valueSelected(currentValue)

        background: Rectangle {
            color: combo.pressed ? Theme.surfaceHover : Theme.surface
            border.color: Theme.border
            radius: Theme.radiusS
        }
        contentItem: Text {
            leftPadding: Theme.spaceM
            text: combo.displayText
            font.pixelSize: Theme.fontS
            color: Theme.textPrimary
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        indicator: Text {
            x: combo.width - width - Theme.spaceS
            text: "▾"
            font.pixelSize: Theme.fontXs
            color: Theme.textSecondary
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    ScrollView {
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            bottom: footer.top
        }
        contentWidth: availableWidth

        Column {
            id: contentCol

            width: Math.min(560, root.width - Theme.spaceXl * 2)
            x: (root.width - width) / 2
            topPadding: Theme.spaceXl
            bottomPadding: Theme.spaceXl
            spacing: 0

            Text {
                text: qsTr("Settings")
                font.pixelSize: Theme.fontXl
                font.weight: Font.Medium
                color: Theme.textPrimary
            }

            Item {
                width: 1
                height: Theme.spaceL
            }

            Row {
                spacing: 0

                Repeater {
                    model: [qsTr("Header"), qsTr("Overlay"), qsTr("About")]

                    delegate: Item {
                        id: tab
                        required property string modelData
                        required property int index

                        width: 100
                        height: 36
                        Accessible.role: Accessible.PageTab
                        Accessible.name: modelData
                        Accessible.selectable: true
                        Accessible.selected: vm.currentTab === index

                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 2
                            color: vm.currentTab === tab.index ? Theme.accent : "transparent"
                        }

                        Text {
                            anchors.centerIn: parent
                            text: tab.modelData
                            font.pixelSize: Theme.fontS
                            font.weight: vm.currentTab === tab.index ? Font.Medium : Font.Normal
                            color: vm.currentTab === tab.index ? Theme.textPrimary : Theme.textSecondary
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: vm.currentTab = tab.index
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: Theme.border
            }

            Item {
                width: 1
                height: Theme.spaceL
            }

            /* ═══════════ Header tab ═══════════ */
            Column {
                width: parent.width
                spacing: Theme.spaceM
                visible: vm.currentTab === 0

                Row {
                    width: parent.width
                    spacing: Theme.spaceM

                    Text {
                        width: 200
                        text: qsTr("Show close button")
                        font.pixelSize: Theme.fontS
                        color: Theme.textPrimary
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    ToggleSwitch {
                        id: showCloseToggle
                        Accessible.name: qsTr("Show close button")

                        anchors.verticalCenter: parent.verticalCenter
                        // A Binding, since the switch assigns checked itself when clicked.
                        Binding on checked { value: vm.headerShowClose }
                        onToggled: (v) => vm.headerShowClose = v
                    }
                }

                Row {
                    width: parent.width
                    spacing: Theme.spaceM

                    Text {
                        width: 200
                        text: qsTr("Show enlarge button")
                        font.pixelSize: Theme.fontS
                        color: Theme.textPrimary
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    ToggleSwitch {
                        id: showExpandToggle
                        Accessible.name: qsTr("Show enlarge button")

                        anchors.verticalCenter: parent.verticalCenter
                        // A Binding, since the switch assigns checked itself when clicked.
                        Binding on checked { value: vm.headerShowExpand }
                        onToggled: (v) => vm.headerShowExpand = v
                    }
                }

                Row {
                    width: parent.width
                    spacing: Theme.spaceM

                    Text {
                        width: 200
                        text: qsTr("Site badge on tiles")
                        font.pixelSize: Theme.fontS
                        color: Theme.textPrimary
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    SettingCombo {
                        objectName: "siteBadgeCombo"
                        width: Theme.scale * 240
                        Accessible.name: qsTr("Site badge on tiles")
                        anchors.verticalCenter: parent.verticalCenter
                        options: vm.siteBadgeOptions
                        boundValue: vm.siteBadge
                        onValueSelected: (value) => vm.siteBadge = value
                    }
                }
            }

            /* ═══════════ Overlay tab ═══════════ */
            Column {
                width: parent.width
                spacing: Theme.spaceM
                visible: vm.currentTab === 1

                Text {
                    text: qsTr("Top row")
                    font.pixelSize: Theme.fontXs
                    color: Theme.textSecondary
                    font.weight: Font.Medium
                }

                Column {
                    width: parent.width
                    spacing: Theme.spaceS

                    Row {
                        width: parent.width
                        spacing: Theme.spaceM

                        Text {
                            width: 80
                            text: qsTr("Left")
                            font.pixelSize: Theme.fontS
                            color: Theme.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        SettingCombo {
                            boundValue: vm.slotTl
                            options: root.slotOptions
                            onValueSelected: (v) => vm.slotTl = v
                        }
                    }

                    TextField {
                        id: customTlField
                        text: vm.customTl

                        width: parent.width
                        height: 32
                        visible: vm.slotTl === "custom"
                        placeholderText: qsTr("Custom text — top left")
                        color: Theme.textPrimary
                        placeholderTextColor: Theme.textDisabled
                        font.pixelSize: Theme.fontS
                        leftPadding: Theme.spaceM
                        selectionColor: Theme.accent
                        onEditingFinished: vm.customTl = text

                        background: Rectangle {
                            color: Theme.surface
                            border.color: customTlField.activeFocus ? Theme.accent : Theme.border
                            radius: Theme.radiusS

                            Behavior on border.color {
                                ColorAnimation {
                                    duration: Theme.durationFast
                                }
                            }
                        }
                    }
                }

                Column {
                    width: parent.width
                    spacing: Theme.spaceS

                    Row {
                        width: parent.width
                        spacing: Theme.spaceM

                        Text {
                            width: 80
                            text: qsTr("Centre")
                            font.pixelSize: Theme.fontS
                            color: Theme.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        SettingCombo {
                            boundValue: vm.slotTc
                            options: root.slotOptions
                            onValueSelected: (v) => vm.slotTc = v
                        }
                    }

                    TextField {
                        id: customTcField
                        text: vm.customTc

                        width: parent.width
                        height: 32
                        visible: vm.slotTc === "custom"
                        placeholderText: qsTr("Custom text — top centre")
                        color: Theme.textPrimary
                        placeholderTextColor: Theme.textDisabled
                        font.pixelSize: Theme.fontS
                        leftPadding: Theme.spaceM
                        selectionColor: Theme.accent
                        onEditingFinished: vm.customTc = text

                        background: Rectangle {
                            color: Theme.surface
                            border.color: customTcField.activeFocus ? Theme.accent : Theme.border
                            radius: Theme.radiusS

                            Behavior on border.color {
                                ColorAnimation {
                                    duration: Theme.durationFast
                                }
                            }
                        }
                    }
                }

                Column {
                    width: parent.width
                    spacing: Theme.spaceS

                    Row {
                        width: parent.width
                        spacing: Theme.spaceM

                        Text {
                            width: 80
                            text: qsTr("Right")
                            font.pixelSize: Theme.fontS
                            color: Theme.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        SettingCombo {
                            boundValue: vm.slotTr
                            options: root.slotOptions
                            onValueSelected: (v) => vm.slotTr = v
                        }
                    }

                    TextField {
                        id: customTrField
                        text: vm.customTr

                        width: parent.width
                        height: 32
                        visible: vm.slotTr === "custom"
                        placeholderText: qsTr("Custom text — top right")
                        color: Theme.textPrimary
                        placeholderTextColor: Theme.textDisabled
                        font.pixelSize: Theme.fontS
                        leftPadding: Theme.spaceM
                        selectionColor: Theme.accent
                        onEditingFinished: vm.customTr = text

                        background: Rectangle {
                            color: Theme.surface
                            border.color: customTrField.activeFocus ? Theme.accent : Theme.border
                            radius: Theme.radiusS

                            Behavior on border.color {
                                ColorAnimation {
                                    duration: Theme.durationFast
                                }
                            }
                        }
                    }
                }

                Item {
                    width: 1
                    height: Theme.spaceS
                }

                Text {
                    text: qsTr("Bottom row")
                    font.pixelSize: Theme.fontXs
                    color: Theme.textSecondary
                    font.weight: Font.Medium
                }

                Column {
                    width: parent.width
                    spacing: Theme.spaceS

                    Row {
                        width: parent.width
                        spacing: Theme.spaceM

                        Text {
                            width: 80
                            text: qsTr("Left")
                            font.pixelSize: Theme.fontS
                            color: Theme.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        SettingCombo {
                            boundValue: vm.slotBl
                            options: root.slotOptions
                            onValueSelected: (v) => vm.slotBl = v
                        }
                    }

                    TextField {
                        id: customBlField
                        text: vm.customBl

                        width: parent.width
                        height: 32
                        visible: vm.slotBl === "custom"
                        placeholderText: qsTr("Custom text — bottom left")
                        color: Theme.textPrimary
                        placeholderTextColor: Theme.textDisabled
                        font.pixelSize: Theme.fontS
                        leftPadding: Theme.spaceM
                        selectionColor: Theme.accent
                        onEditingFinished: vm.customBl = text

                        background: Rectangle {
                            color: Theme.surface
                            border.color: customBlField.activeFocus ? Theme.accent : Theme.border
                            radius: Theme.radiusS

                            Behavior on border.color {
                                ColorAnimation {
                                    duration: Theme.durationFast
                                }
                            }
                        }
                    }
                }

                Column {
                    width: parent.width
                    spacing: Theme.spaceS

                    Row {
                        width: parent.width
                        spacing: Theme.spaceM

                        Text {
                            width: 80
                            text: qsTr("Centre")
                            font.pixelSize: Theme.fontS
                            color: Theme.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        SettingCombo {
                            boundValue: vm.slotBc
                            options: root.slotOptions
                            onValueSelected: (v) => vm.slotBc = v
                        }
                    }

                    TextField {
                        id: customBcField
                        text: vm.customBc

                        width: parent.width
                        height: 32
                        visible: vm.slotBc === "custom"
                        placeholderText: qsTr("Custom text — bottom centre")
                        color: Theme.textPrimary
                        placeholderTextColor: Theme.textDisabled
                        font.pixelSize: Theme.fontS
                        leftPadding: Theme.spaceM
                        selectionColor: Theme.accent
                        onEditingFinished: vm.customBc = text

                        background: Rectangle {
                            color: Theme.surface
                            border.color: customBcField.activeFocus ? Theme.accent : Theme.border
                            radius: Theme.radiusS

                            Behavior on border.color {
                                ColorAnimation {
                                    duration: Theme.durationFast
                                }
                            }
                        }
                    }
                }

                Column {
                    width: parent.width
                    spacing: Theme.spaceS

                    Row {
                        width: parent.width
                        spacing: Theme.spaceM

                        Text {
                            width: 80
                            text: qsTr("Right")
                            font.pixelSize: Theme.fontS
                            color: Theme.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        SettingCombo {
                            boundValue: vm.slotBr
                            options: root.slotOptions
                            onValueSelected: (v) => vm.slotBr = v
                        }
                    }

                    TextField {
                        id: customBrField
                        text: vm.customBr

                        width: parent.width
                        height: 32
                        visible: vm.slotBr === "custom"
                        placeholderText: qsTr("Custom text — bottom right")
                        color: Theme.textPrimary
                        placeholderTextColor: Theme.textDisabled
                        font.pixelSize: Theme.fontS
                        leftPadding: Theme.spaceM
                        selectionColor: Theme.accent
                        onEditingFinished: vm.customBr = text

                        background: Rectangle {
                            color: Theme.surface
                            border.color: customBrField.activeFocus ? Theme.accent : Theme.border
                            radius: Theme.radiusS

                            Behavior on border.color {
                                ColorAnimation {
                                    duration: Theme.durationFast
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: Theme.border
                }

                /* ----- Font size ----- */
                Row {
                    width: parent.width
                    spacing: Theme.spaceM

                    Text {
                        width: 120
                        text: qsTr("Font size")
                        font.pixelSize: Theme.fontS
                        color: Theme.textPrimary
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    SettingCombo {
                        boundValue: vm.fontSize
                        options: root.fontOptions
                        onValueSelected: (v) => vm.fontSize = v
                    }
                }

                /* ----- Text colour ----- */
                Column {
                    width: parent.width
                    spacing: Theme.spaceS

                    Text {
                        text: qsTr("Text colour")
                        font.pixelSize: Theme.fontXs
                        color: Theme.textSecondary
                    }

                    Row {
                        spacing: Theme.spaceS

                        Repeater {
                            model: root.colorPresets

                            delegate: Rectangle {
                                id: swatch
                                required property string modelData

                                width: 28
                                height: 28
                                radius: Theme.radiusS
                                color: modelData
                                border.color: vm.textColor === modelData ? Theme.accent : Theme.border
                                border.width: vm.textColor === modelData ? 2 : 1

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: vm.textColor = swatch.modelData
                                }

                                Behavior on border.color {
                                    ColorAnimation {
                                        duration: Theme.durationFast
                                    }
                                }
                            }
                        }

                        TextField {
                            id: colorHexField

                            width: 90
                            height: 28
                            text: vm.textColor
                            color: Theme.textPrimary
                            placeholderTextColor: Theme.textDisabled
                            font.pixelSize: Theme.fontXs
                            font.family: "monospace"
                            leftPadding: Theme.spaceS
                            selectionColor: Theme.accent
                            // The view model ignores text that isn't a color, which reverts this.
                            onEditingFinished: vm.textColor = text

                            background: Rectangle {
                                color: Theme.surface
                                border.color: colorHexField.activeFocus ? Theme.accent : Theme.border
                                radius: Theme.radiusS

                                Behavior on border.color {
                                    ColorAnimation {
                                        duration: Theme.durationFast
                                    }
                                }
                            }
                        }
                    }
                }

                /* ----- Background opacity ----- */
                Column {
                    width: parent.width
                    spacing: Theme.spaceS

                    Row {
                        spacing: Theme.spaceM

                        Text {
                            text: qsTr("Background opacity")
                            font.pixelSize: Theme.fontXs
                            color: Theme.textSecondary
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Text {
                            text: Math.round(opacitySlider.value * 100) + " %"
                            font.pixelSize: Theme.fontXs
                            color: Theme.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    Slider {
                        id: opacitySlider

                        width: parent.width
                        from: 0
                        to: 1
                        stepSize: 0.05
                        value: vm.bgOpacity
                        onMoved: vm.bgOpacity = value

                        background: Rectangle {
                            x: opacitySlider.leftPadding
                            y: opacitySlider.topPadding + opacitySlider.availableHeight / 2 - height / 2
                            width: opacitySlider.availableWidth
                            height: 4
                            radius: 2
                            color: Theme.border

                            Rectangle {
                                width: opacitySlider.visualPosition * parent.width
                                height: parent.height
                                radius: 2
                                color: Theme.accent
                            }
                        }

                        handle: Rectangle {
                            x: opacitySlider.leftPadding + opacitySlider.visualPosition * (opacitySlider.availableWidth - width)
                            y: opacitySlider.topPadding + opacitySlider.availableHeight / 2 - height / 2
                            width: 16
                            height: 16
                            radius: 8
                            color: opacitySlider.pressed ? Qt.darker(Theme.accent, 1.1) : "white"
                            border.color: Theme.accent
                            border.width: 2
                        }
                    }
                }
            }

            /* ═══════════ About tab ═══════════ */
            Column {
                width: parent.width
                spacing: Theme.spaceM
                visible: vm.currentTab === 2

                Row {
                    width: parent.width
                    spacing: Theme.spaceM

                    Text {
                        width: 200
                        text: qsTr("Version")
                        font.pixelSize: Theme.fontS
                        color: Theme.textPrimary
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    Text {
                        objectName: "aboutVersionText"
                        text: Qt.application.version
                        Accessible.role: Accessible.StaticText
                        Accessible.name: qsTr("Version")
                        Accessible.description: text
                        font.pixelSize: Theme.fontS
                        color: Theme.textSecondary
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.border }

                Text {
                    text: qsTr("Connected sites")
                    font.pixelSize: Theme.fontXs
                    color: Theme.textSecondary
                    font.weight: Font.Medium
                }

                Text {
                    objectName: "aboutNoSitesText"
                    visible: SiteManager.count === 0
                    text: qsTr("No sites connected")
                    font.pixelSize: Theme.fontS
                    color: Theme.textDisabled
                }

                Column {
                    width: parent.width
                    spacing: Theme.spaceS
                    visible: SiteManager.count > 0

                    Repeater {
                        model: SiteManager

                        delegate: Row {
                            id: siteRow
                            required property string siteId
                            required property string siteName
                            required property string siteVersion

                            objectName: "aboutSiteRow_" + siteId
                            Accessible.role: Accessible.StaticText
                            Accessible.name: siteName
                            Accessible.description: siteVersion.length > 0 ? siteVersion : qsTr("Not connected")
                            width: parent.width
                            spacing: Theme.spaceM

                            Text {
                                width: 200
                                text: siteRow.siteName
                                font.pixelSize: Theme.fontS
                                color: Theme.textPrimary
                                elide: Text.ElideRight
                                anchors.verticalCenter: parent.verticalCenter
                            }

                            Text {
                                objectName: "aboutSiteVersionText"
                                text: siteRow.siteVersion.length > 0 ? siteRow.siteVersion : qsTr("Not connected")
                                font.pixelSize: Theme.fontS
                                color: Theme.textSecondary
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.border }

                Text {
                    text: qsTr("Open-source licenses")
                    font.pixelSize: Theme.fontXs
                    color: Theme.textSecondary
                    font.weight: Font.Medium
                }

                Column {
                    width: parent.width
                    spacing: Theme.spaceS

                    Text {
                        objectName: "aboutQtLicenseText"
                        width: parent.width
                        text: qsTr("Qt 6 — GNU Lesser General Public License v3 (LGPLv3). This application links to Qt dynamically; the Qt libraries used by this application may be replaced with a compatible version. See qt.io/licensing for details.")
                        font.pixelSize: Theme.fontXs
                        color: Theme.textSecondary
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        objectName: "aboutTablerLicenseText"
                        width: parent.width
                        text: qsTr("Tabler Icons — MIT License. Copyright © Paweł Kuna and contributors.")
                        font.pixelSize: Theme.fontXs
                        color: Theme.textSecondary
                        wrapMode: Text.WordWrap
                    }
                }
            }

        }
    }

    /* ----- Fixed footer ----- */
    Rectangle {
        id: footer

        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        height: 56
        color: Theme.surface

        Rectangle {
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
            }
            height: 1
            color: Theme.border
        }

        Row {
            anchors {
                right: parent.right
                rightMargin: Theme.spaceXl
                verticalCenter: parent.verticalCenter
            }
            spacing: Theme.spaceS

            Rectangle {
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Cancel")
                width: 80
                height: 32
                radius: Theme.radiusS
                color: cancelMouse.containsMouse ? Theme.surfaceHover : "transparent"
                border.color: Theme.border

                Text {
                    anchors.centerIn: parent
                    text: qsTr("Cancel")
                    font.pixelSize: Theme.fontS
                    color: Theme.textPrimary
                }

                MouseArea {
                    id: cancelMouse

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: vm.reset()
                }

                Behavior on color {
                    ColorAnimation {
                        duration: Theme.durationFast
                    }
                }
            }

            Rectangle {
                Accessible.role: Accessible.Button
                objectName: "settingsApplyButton"
                Accessible.name: qsTr("Apply")
                width: 80
                height: 32
                radius: Theme.radiusS
                color: applyMouse.containsMouse ? Qt.darker(Theme.accent, 1.1) : Theme.accent

                Text {
                    anchors.centerIn: parent
                    text: qsTr("Apply")
                    font.pixelSize: Theme.fontS
                    font.weight: Font.Medium
                    color: Theme.textOnAccent
                }

                MouseArea {
                    id: applyMouse

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: vm.apply()
                }

                Behavior on color {
                    ColorAnimation {
                        duration: Theme.durationFast
                    }
                }
            }
        }
    }
}
