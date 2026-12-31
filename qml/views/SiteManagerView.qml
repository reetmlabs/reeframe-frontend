// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic

Item {
    id: root

    // Tracks which site the confirm dialog is acting on.
    property string pendingSiteId: ""
    property string pendingSiteName: ""

    /* ----- Undoable delete -----
       See CameraPanel.qml for the full rationale. Confirming a removal
       hides the row and defers the real SiteManager.removeSite() call
       until the undo window elapses, so "Undo" just cancels a call that
       was never sent rather than needing to re-create anything. */
    property int undoWindowMs: 5000
    property var _deleteRequested: ({})

    function isSitePendingDelete(id) {
        // Reading version re-evaluates callers' bindings, see PendingDeleteQueue.qml.
        return pendingDeletes.version >= 0
            && (pendingDeletes.isPending(id) || root._deleteRequested[id] === true)
    }

    function requestRemoveSite(id, name) {
        root._deleteRequested[id] = true
        pendingDeletes.schedule(id, root.undoWindowMs, function() {
            SiteManager.removeSite(id)
        })
        toast.showWithAction(qsTr("Removed \"%1\"").arg(name), qsTr("Undo"), [id], root.undoWindowMs)
    }

    // Cancels one or more pending deletes; exposed as its own function so
    // it's directly callable from tests. See CameraPanel.qml's undoDelete
    // for why the flag is cleared before cancel() rather than after.
    function undoDelete(ids) {
        for (const id of ids) {
            if (!pendingDeletes.isPending(id))
                continue
            delete root._deleteRequested[id]
            pendingDeletes.cancel(id)
        }
    }

    PendingDeleteQueue { id: pendingDeletes }

    // Explicit z rather than relying on declaration order: this is
    // declared before the ListView below, and without a z override the
    // ListView's later declaration would stack on top and both hide the
    // toast and swallow clicks meant for its "Undo" button.
    Toast {
        id: toast
        z: 10
        onActionTriggered: (data) => root.undoDelete(data)
    }

    // ----- Header -----
    Rectangle {
        id: header
        height: 44
        color: "transparent"
        anchors { left: parent.left; right: parent.right; top: parent.top }

        Text {
            text: qsTr("Sites")
            font.pixelSize: Theme.fontM
            font.weight: Font.Medium
            color: Theme.textPrimary
            anchors { left: parent.left; leftMargin: Theme.spaceL; verticalCenter: parent.verticalCenter }
        }

        Rectangle {
            id: addBtn
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("+ Add Site")
            objectName: "addSiteButton"
            width: 100
            height: 30
            radius: Theme.radiusS
            color: addMouse.containsMouse ? Qt.darker(Theme.accent, 1.1) : Theme.accent
            anchors { right: parent.right; rightMargin: Theme.spaceL; verticalCenter: parent.verticalCenter }
            // Direct mode adds a site by address; Coordinator mode registers
            // one on the Coordinator.
            visible: Sites.canAddSite

            Text {
                anchors.centerIn: parent
                text: qsTr("+ Add Site")
                font.pixelSize: Theme.fontS
                font.weight: Font.Medium
                color: Theme.textOnAccent
            }

            MouseArea {
                id: addMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: Sites.coordinatorMode ? Sites.beginRegistration() : Connection.requestAddSite()
            }

            Behavior on color { ColorAnimation { duration: Theme.durationFast } }
        }

        // The other way to reach sites. It asks first and says what goes.
        ToolbarButton {
            objectName: "switchConnectionModeButton"
            anchors { right: addBtn.visible ? addBtn.left : parent.right; rightMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
            visible: Connection.mode !== "none"
            text: Connection.mode === "coordinator" ? qsTr("Use direct sites instead…")
                                                    : qsTr("Use a Coordinator instead…")
            showText: true
            iconSize: 0
            onClicked: Connection.mode === "coordinator" ? Connection.requestSwitchToDirect()
                                                         : Connection.requestAddCoordinator()
        }

        Rectangle {
            height: 1
            color: Theme.border
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        }
    }

    // ----- Opened site the Coordinator won't open -----
    // The Pro explanation shows in place of the site's cameras.
    ProNotice {
        id: proSiteNotice
        objectName: "proSiteNotice"
        anchors { left: parent.left; right: parent.right; top: header.bottom }
        height: implicitHeight
        text: Sites.proSiteText
        pro: true
        onDismissed: Sites.closeProSite()
    }

    // ----- Site list -----
    ListView {
        id: list
        model: SiteManager
        clip: true
        anchors {
            left: parent.left
            right: parent.right
            top: proSiteNotice.bottom
            bottom: parent.bottom
        }

        delegate: Rectangle {
            id: row
            objectName: "siteRow_" + siteId

            required property string siteId
            required property string siteName
            required property int siteWorstStatus
            required property string sitePrimaryUrl
            required property string siteVersion
            required property string siteCoordinatorUrl
            required property bool siteProRequired
            required property string siteLiveVideo
            required property int index

            readonly property var client: SiteManager.clientForSite(row.siteId)
            readonly property bool hasSession: row.client !== null && row.client.hasSession

            width: list.width
            height: visible ? 52 : 0
            visible: !root.isSitePendingDelete(siteId)
            color: rowMouse.containsMouse ? Theme.surfaceHover : "transparent"
            opacity: row.siteProRequired ? 0.85 : 1

            Accessible.role: Accessible.ListItem
            Accessible.name: row.siteProRequired ? qsTr("%1, Pro required").arg(row.siteName) : row.siteName

            // Below the buttons, so they keep their own clicks. Opening a
            // site the Coordinator won't open shows the Pro explanation.
            MouseArea {
                id: rowMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: Sites.openSite(row.siteId)
            }

            // Left accent bar when online
            Rectangle {
                visible: row.siteWorstStatus === 2
                width: 2
                color: Theme.accent
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
            }

            StatusDot {
                id: dot
                status: row.siteWorstStatus
                anchors { left: parent.left; leftMargin: Theme.spaceL; verticalCenter: parent.verticalCenter }
            }

            // The site's badge; clicking it edits the code and colour.
            AbstractButton {
                id: badgeButton
                readonly property var badge: SiteFacts.badges[row.siteId] ?? ({ code: "" })
                objectName: "siteBadgeButton_" + row.siteId
                visible: badge.code.length > 0
                width: visible ? implicitWidth : 0
                implicitWidth: rowBadge.implicitWidth + 4
                implicitHeight: rowBadge.implicitHeight + 4
                anchors { left: dot.right; leftMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
                hoverEnabled: true
                focusPolicy: Qt.TabFocus
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Edit badge of %1, now %2").arg(row.siteName).arg(badge.code)
                onClicked: SiteBadgeEdit.open(row.siteId)
                background: Rectangle {
                    radius: 3
                    color: badgeButton.hovered ? Theme.surfaceHover : "transparent"
                    border.width: badgeButton.visualFocus ? 2 : 0
                    border.color: Theme.focus
                }
                contentItem: Item {
                    SiteBadge {
                        id: rowBadge
                        anchors.centerIn: parent
                        code: badgeButton.badge.code
                        swatch: badgeButton.badge.color ?? Theme.textTertiary
                        size: 18
                    }
                }
            }

            // Right-side buttons
            Row {
                id: rightButtons
                anchors { right: parent.right; rightMargin: Theme.spaceM; verticalCenter: parent.verticalCenter }
                spacing: Theme.spaceS

                // Pro required: the Coordinator keeps the site but won't open it.
                Rectangle {
                    objectName: "siteProBadge_" + row.siteId
                    visible: row.siteProRequired
                    anchors.verticalCenter: parent.verticalCenter
                    width: proBadgeRow.implicitWidth + Theme.spaceS * 2
                    height: 22
                    radius: height / 2
                    color: Theme.bgSelected
                    Accessible.role: Accessible.StaticText
                    Accessible.name: qsTr("Pro required")

                    Row {
                        id: proBadgeRow
                        anchors.centerIn: parent
                        spacing: Theme.spaceXs
                        TblIcon { source: "qrc:/tb/crown.svg"; size: Theme.iconS; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            text: qsTr("Pro required")
                            font.pixelSize: Theme.fontXs
                            color: Theme.accent
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }

                ToolbarButton {
                    objectName: "siteProLearnMore_" + row.siteId
                    visible: row.siteProRequired
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Learn more")
                    Accessible.name: qsTr("Learn more about %1").arg(row.siteName)
                    showText: true
                    iconSize: 0
                    onClicked: Sites.openSite(row.siteId)
                }

                // How this site's live video arrives: WebRTC, falling back
                // to the restream, WebRTC only, or the restream only.
                UiComboBox {
                    id: liveVideoChoice
                    objectName: "siteLiveVideo_" + row.siteId
                    visible: !row.siteProRequired
                    anchors.verticalCenter: parent.verticalCenter
                    model: SiteManager.liveVideoOptions
                    value: row.siteLiveVideo
                    label: qsTr("Live video for %1").arg(row.siteName)
                    onChosen: (value) => SiteManager.setLiveVideo(row.siteId, value)
                    UiToolTip {
                        visible: liveVideoChoice.hovered
                        text: qsTr("Live video")
                    }
                }

                // Retry, only shown on error
                Rectangle {
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Retry")
                    visible: row.siteWorstStatus === 3 && !row.siteProRequired
                    width: visible ? 56 : 0
                    height: 28
                    radius: Theme.radiusS
                    color: retryMouse.containsMouse ? Theme.surfaceHover : "transparent"
                    border.color: Theme.border

                    Text {
                        anchors.centerIn: parent
                        text: qsTr("Retry")
                        font.pixelSize: Theme.fontXs
                        color: Theme.textPrimary
                    }

                    MouseArea {
                        id: retryMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: SiteManager.checkHealth(row.siteId)
                    }

                    Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                }

                Rectangle {
                    width: 28
                    height: 28
                    radius: Theme.radiusS
                    color: removeMouse.containsMouse ? Qt.rgba(Theme.error.r, Theme.error.g, Theme.error.b, 0.15) : "transparent"

                    Text {
                        anchors.centerIn: parent
                        text: "✕"
                        font.pixelSize: Theme.fontXs
                        color: removeMouse.containsMouse ? Theme.error : Theme.textSecondary
                    }

                    MouseArea {
                        id: removeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.pendingSiteId = row.siteId
                            root.pendingSiteName = row.siteName
                            confirmDialog.open()
                        }
                    }

                    Behavior on color { ColorAnimation { duration: Theme.durationFast } }
                }
            }

            // Status / version label
            Text {
                id: statusLabel
                visible: !row.siteProRequired
                anchors {
                    right: rightButtons.left
                    rightMargin: Theme.spaceM
                    verticalCenter: parent.verticalCenter
                }
                text: {
                    switch (row.siteWorstStatus) {
                    case 2:  return row.siteVersion.length ? row.siteVersion : qsTr("Online")
                    case 1:  return qsTr("Connecting…")
                    case 3:  return qsTr("Error")
                    default: return qsTr("Disconnected")
                    }
                }
                font.pixelSize: Theme.fontXs
                color: {
                    switch (row.siteWorstStatus) {
                    case 2:  return Theme.textSecondary
                    case 1:  return Theme.warning
                    case 3:  return Theme.error
                    default: return Theme.textDisabled
                    }
                }
            }

            // Name + URL
            Column {
                anchors {
                    left: badgeButton.right
                    leftMargin: Theme.spaceM
                    right: statusLabel.left
                    rightMargin: Theme.spaceM
                    verticalCenter: parent.verticalCenter
                }
                spacing: 2

                Text {
                    text: row.siteName
                    font.pixelSize: Theme.fontS
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                    elide: Text.ElideRight
                    width: parent.width
                }

                Text {
                    text: row.sitePrimaryUrl
                    font.pixelSize: Theme.fontXs
                    color: Theme.textDisabled
                    elide: Text.ElideRight
                    width: parent.width
                }

                Text {
                    objectName: "siteRowSessionLabel_" + row.siteId
                    text: row.siteProRequired ? qsTr("Not opened on Community")
                        : row.hasSession ? qsTr("Signed in as %1").arg(row.client.username)
                                         : qsTr("Not signed in")
                    font.pixelSize: Theme.fontXs
                    color: row.hasSession ? Theme.success : Theme.textDisabled
                    elide: Text.ElideRight
                    width: parent.width
                }
            }

            Behavior on color { ColorAnimation { duration: Theme.durationFast } }
        }
    }

    // Declared after the ListView above (not before) so it stacks on top.
    // ListView is a Flickable and captures press events across its full
    // bounds even with zero delegates, which would otherwise swallow clicks
    // on this button.
    EmptyState {
        objectName: "sitesEmptyState"
        visible: SiteManager.count === 0
        anchors.centerIn: parent
        icon: "qrc:/tb/world.svg"
        title: CoordinatorManager.isCoordinatorMode ? qsTr("No sites available")
                                                    : qsTr("No sites connected")
        message: CoordinatorManager.isCoordinatorMode
                 ? qsTr("Add a site, or ask a Coordinator admin to give you access to one.")
                 : qsTr("Connect to a backend to get started.")
        actionText: Sites.canAddSite ? qsTr("+ Add Site") : ""
        onActionClicked: Sites.coordinatorMode ? Sites.beginRegistration() : Connection.requestAddSite()
    }

    // ----- Dialogs -----
    AddSiteDialog {
        id: addDialog
        visible: Connection.pendingAdd === "site"
        onClosed: Connection.clearPendingAdd()
    }

    RegisterSiteDialog {}

    ConfirmDialog {
        id: confirmDialog
        title: qsTr("Remove site")
        message: qsTr("Remove this site and disconnect from all its nodes?")
        confirmLabel: qsTr("Remove")
        onConfirmed: root.requestRemoveSite(root.pendingSiteId, root.pendingSiteName)
    }
}
