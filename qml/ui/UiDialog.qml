// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// A modal dialog: title, close button, the content and a footer row of
// buttons. Escape closes it. Open and close it from a view model's state.
Popup {
    id: root

    property string title: ""
    property string iconName: ""
    default property alias body: body.data
    // The buttons, right-aligned at the bottom.
    property alias buttons: footerRow.data
    property real dialogWidth: Math.round(440 * Theme.scale)

    modal: true
    focus: true
    anchors.centerIn: Overlay.overlay
    padding: 0
    closePolicy: Popup.CloseOnEscape

    background: Rectangle {
        color: Theme.bgRaised
        border.color: Theme.border
        radius: Theme.radiusM
    }
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.5) }

    contentItem: Column {
        width: root.dialogWidth
        Accessible.role: Accessible.Dialog
        Accessible.name: root.title

        Item {
            width: parent.width
            height: Theme.controlHeight + Theme.spaceM * 2
            TblIcon {
                id: titleIcon
                visible: root.iconName.length > 0
                anchors { left: parent.left; leftMargin: Theme.spaceL; verticalCenter: parent.verticalCenter }
                source: root.iconName.length > 0 ? "qrc:/tb/" + root.iconName + ".svg" : ""
                size: Theme.iconM
                color: Theme.textPrimary
            }
            Text {
                anchors { left: titleIcon.visible ? titleIcon.right : parent.left
                          leftMargin: titleIcon.visible ? Theme.spaceS : Theme.spaceL
                          verticalCenter: parent.verticalCenter }
                text: root.title
                font.pixelSize: Theme.fontL
                font.weight: Font.DemiBold
                color: Theme.textPrimary
                Accessible.role: Accessible.Heading
                Accessible.name: text
            }
            UiButton {
                objectName: "dialogClose"
                anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                variant: "ghost"
                iconName: "x"
                toolTip: qsTr("Close")
                onClicked: root.close()
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
        }

        Item {
            width: parent.width
            implicitHeight: body.childrenRect.height + Theme.spaceL * 2
            height: implicitHeight
            Item {
                id: body
                x: Theme.spaceL
                y: Theme.spaceL
                width: parent.width - Theme.spaceL * 2
                height: childrenRect.height
            }
        }

        Item {
            width: parent.width
            height: footerRow.children.length > 0 ? Theme.controlHeight + Theme.spaceM * 2 : 0
            visible: footerRow.children.length > 0
            Rectangle { width: parent.width; height: 1; color: Theme.border }
            Row {
                id: footerRow
                anchors { right: parent.right; rightMargin: Theme.spaceL; verticalCenter: parent.verticalCenter }
                spacing: Theme.spaceS
            }
        }
    }
}
