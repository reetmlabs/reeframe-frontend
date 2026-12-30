// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

// Hour, minute and second of a DateTimePickerModel, with its zone after
// them. Up and Down step a field; typing two digits moves to the next one;
// Enter activates.
FocusScope {
    id: root

    required property DateTimePickerModel model

    signal activated()

    implicitWidth: row.implicitWidth
    implicitHeight: Theme.controlHeight

    component Field: TextField {
        id: field
        required property int which
        required property string value
        property Item next: null

        text: value
        width: Math.round(34 * Theme.scale)
        height: Theme.controlHeight
        horizontalAlignment: Text.AlignHCenter
        maximumLength: 2
        inputMethodHints: Qt.ImhDigitsOnly
        validator: RegularExpressionValidator { regularExpression: /[0-9]{0,2}/ }
        color: Theme.textPrimary
        selectionColor: Theme.accent
        selectedTextColor: Theme.textOnAccent
        font.pixelSize: Theme.fontM
        font.features: { "tnum": 1 }
        padding: 0
        Accessible.role: Accessible.SpinBox

        onActiveFocusChanged: if (activeFocus) selectAll()
        onTextEdited: if (text.length === 2 && next) next.forceActiveFocus()
        // The model turns text out of range back; the field shows its value.
        onEditingFinished: { root.model.setFieldText(which, text); text = value }
        onValueChanged: text = value
        Keys.onUpPressed: root.model.step(which, 1)
        Keys.onDownPressed: root.model.step(which, -1)
        Keys.onReturnPressed: { root.model.setFieldText(which, text); root.activated() }
        Keys.onEnterPressed: { root.model.setFieldText(which, text); root.activated() }

        background: Rectangle {
            radius: Theme.radiusS
            color: Theme.bgWork
            border.color: field.activeFocus ? Theme.focus : Theme.border
            border.width: field.activeFocus ? 2 : 1
        }
    }

    component Colon: Text {
        text: ":"
        color: Theme.textSecondary
        font.pixelSize: Theme.fontM
        anchors.verticalCenter: parent.verticalCenter
    }

    Row {
        id: row
        spacing: Theme.spaceXs

        TblIcon {
            anchors.verticalCenter: parent.verticalCenter
            source: "qrc:/tb/clock.svg"
            size: Theme.iconS
            color: Theme.textSecondary
        }
        Field {
            id: hour
            objectName: "timeFieldHour"
            focus: true
            which: DateTimePickerModel.Hour
            value: root.model.hourText
            next: minute
            Accessible.name: qsTr("Hour")
        }
        Colon {}
        Field {
            id: minute
            objectName: "timeFieldMinute"
            which: DateTimePickerModel.Minute
            value: root.model.minuteText
            next: second
            Accessible.name: qsTr("Minute")
        }
        Colon {}
        Field {
            id: second
            objectName: "timeFieldSecond"
            which: DateTimePickerModel.Second
            value: root.model.secondText
            Accessible.name: qsTr("Second")
        }
        Text {
            id: zone
            objectName: "timeFieldZone"
            anchors.verticalCenter: parent.verticalCenter
            leftPadding: Theme.spaceXs
            text: root.model.zoneText
            color: Theme.textSecondary
            font.pixelSize: Theme.fontS
            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr("Time zone %1").arg(root.model.zoneName)

            HoverHandler { id: zoneHover }
            UiToolTip {
                visible: zoneHover.hovered
                text: root.model.zoneName
            }
        }
    }
}
