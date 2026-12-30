// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

import QtQuick

Item {
    id: root

    readonly property alias liveArea: liveArea

    /* ----- Top bar ----- */
    ShellTopBar {
        id: topBar
        objectName: "topBar"
        anchors { left: parent.left; right: parent.right; top: parent.top }
        toolbar: root.currentAreaItem ? root.currentAreaItem.toolbar : null
        onSignInRequested: root._maybeShowCoordinatorSignIn()
    }

    /* ----- Status bar ----- */
    StatusBar {
        id: statusBar
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
    }

    /* ----- Icon column ----- */
    IconRail {
        id: iconRail
        objectName: "iconRail"
        anchors { left: parent.left; top: topBar.bottom; bottom: statusBar.top }
    }

    /* ----- Areas -----
       Live is always there, so its video keeps running in every other area.
       The others are made the first time they open and then kept. */
    component AreaSlot: Loader {
        required property string areaId
        property bool _made: false
        anchors.fill: parent
        visible: Shell.currentArea === areaId
        active: visible || _made
        onLoaded: _made = true
    }

    readonly property AreaLayout currentAreaItem: {
        if (Shell.currentArea === "live")
            return liveArea
        for (let i = 0; i < areasHost.children.length; ++i) {
            const slot = areasHost.children[i]
            if (slot !== liveArea && slot.visible)
                return slot.item as AreaLayout
        }
        return null
    }

    Item {
        id: areasHost
        anchors { left: iconRail.right; right: parent.right; top: topBar.bottom; bottom: statusBar.top }

        LiveArea {
            id: liveArea
            objectName: "liveArea"
            anchors.fill: parent
            visible: Shell.currentArea === "live"
        }

        AreaSlot {
            areaId: "search"
            sourceComponent: SearchArea { objectName: "searchArea" }
        }
        AreaSlot {
            areaId: "events"
            sourceComponent: EventsArea { objectName: "eventsArea" }
        }
        AreaSlot {
            areaId: "cameras"
            sourceComponent: CamerasArea { objectName: "camerasArea" }
        }
        AreaSlot {
            id: automationSlot
            areaId: "automation"
            sourceComponent: AutomationArea { objectName: "automationArea" }
        }
        AreaSlot {
            areaId: "sites"
            sourceComponent: SitesArea { objectName: "sitesArea" }
        }
        AreaSlot {
            areaId: "users"
            sourceComponent: UsersArea { objectName: "usersArea" }
        }
        AreaSlot {
            areaId: "audit"
            sourceComponent: AuditArea { objectName: "auditArea" }
        }
        AreaSlot {
            areaId: "health"
            sourceComponent: HealthArea { objectName: "healthArea" }
        }
    }

    // First run covers Live's work area while there is no site.
    FirstRunPage {
        objectName: "firstRunPage"
        anchors { left: iconRail.right; right: parent.right; top: topBar.bottom; bottom: statusBar.top }
        visible: FirstRun.active && Shell.currentArea === "live"
    }

    SettingsWindow { id: settingsWindow; objectName: "settingsWindow" }
    ShortcutSheet { id: shortcutSheet; objectName: "shortcutSheet" }

    /* ----- Camera drag ghost -----
       Root-level so its coordinate space spans the whole window, crossing
       from CameraPanel into MatrixView. Tracks DragSession's live cursor
       position and is the item DropArea.containsDrag actually checks
       against. See DragSession.qml for why this indirection exists. */
    Rectangle {
        id: dragGhost
        objectName: "dragGhost"
        visible: DragSession.active
        z: 1000
        width: 160
        height: 32
        x: DragSession.globalX - width / 2
        y: DragSession.globalY - height / 2
        radius: Theme.radiusS
        color: Theme.surfaceCard
        border.color: blocked ? Theme.error : Theme.accent
        border.width: 1
        opacity: 0.9

        // A camera already assigned to a tile cannot be dropped anywhere.
        // MatrixView.qml's DropArea handlers enforce this on the drop side;
        // this mirrors it as drag feedback.
        readonly property bool blocked: DragSession.active
            && TileLayoutModel.hasCameraAssigned(DragSession.cameraId, DragSession.siteId)

        /* Drag.keys is still used for DropArea matching/highlighting
           (containsDrag), but the actual payload is read from DragSession
           directly by the DropArea handlers in MatrixView.qml, not via
           Drag.mimeData/getDataAsString. mimeData set here never reaches
           the drop event (DropArea always sees an empty formats list, even
           though Drag.mimeData read back off this item shows the right
           value right up to the drop). Both ends already share
           DragSession, so it carries the payload instead. */
        Drag.keys: ["cameraId"]
        Drag.hotSpot: Qt.point(width / 2, height / 2)

        /* Drag.start()/drop() are called imperatively rather than via a
           reactive Drag.active binding: binding active straight to
           DragSession.active tracks position/DropArea overlap fine, but
           never actually delivers a drop to the DropArea underneath when
           it goes back to false. Only an explicit Drag.drop() call does. */
        Connections {
            target: DragSession
            function onActiveChanged() {
                if (DragSession.active)
                    dragGhost.Drag.start()
                else
                    dragGhost.Drag.drop()
            }
        }

        Text {
            anchors { left: parent.left; right: errorIcon.left; verticalCenter: parent.verticalCenter }
            anchors.margins: Theme.spaceS
            text: DragSession.cameraName
            color: Theme.textPrimary
            font.pixelSize: Theme.fontXs
            elide: Text.ElideRight
        }

        TblIcon {
            id: errorIcon
            visible: dragGhost.blocked
            source: "qrc:/tb/x.svg"
            color: Theme.error
            size: 14
            anchors { right: parent.right; rightMargin: Theme.spaceXs; verticalCenter: parent.verticalCenter }
        }
    }

    /* ----- Global command palette -----
       Root-level, above dragGhost's z: 1000, so it overlays every view
       regardless of what's currently pushed on the content stack. */
    CommandPalette {
        id: commandPalette
        objectName: "commandPalette"

        onCameraActivated: (cameraId) => {
            Shell.currentArea = "live"
            Shell.sidePanelVisible = true
            if (liveArea.cameraPanel)
                liveArea.cameraPanel.flashCamera(cameraId)
            // Another site's camera is shown in Other sites instead.
            SiteCameras.reveal(cameraId)
        }

        // The list comes back from under an open editor or run.
        onPipelineActivated: (pipelineId) => {
            Shell.setSection("automation", "pipelines")
            Shell.currentArea = "automation"
            const area = automationSlot.item as AutomationArea
            if (area && area.stack.depth > 1)
                area.stack.pop(null)
            const pipelines = (area ? area.stack.currentItem : null) as PipelineListView
            if (pipelines)
                pipelines.expandPipeline(pipelineId)
        }

        onSourceActivated: (sourceId) => {
            Shell.setSection("automation", "sources")
            Shell.currentArea = "automation"
            const area = automationSlot.item as AutomationArea
            if (area && area.stack.depth > 1)
                area.stack.pop(null)
            const sources = (area ? area.stack.currentItem : null) as SourceListView
            if (sources)
                sources.flashSource(sourceId)
        }
    }

    CommandAction {
        commandId: "search.open"
        onTriggered: commandPalette.open()
    }
    CommandAction {
        commandId: "shortcuts.open"
        onTriggered: shortcutSheet.open()
    }

    /* ----- Toasts -----
       Bottom right above the status bar. PendingDeletes (see that file)
       asks for its Undo toast here, since a page-local one would be
       destroyed by App.qml's own StackView before a deferred delete could
       show anything. */
    ToastStack {
        objectName: "toastStack"
        // Left of an open inspector, so its Save button stays reachable.
        anchors { right: parent.right; bottom: statusBar.top; margins: Theme.spaceM }
        anchors.rightMargin: Theme.spaceM + (root.currentAreaItem && root.currentAreaItem.inspectorShown
                                             ? Theme.inspectorWidth : 0)
        z: 1500
    }

    Connections {
        target: PendingDeletes
        function onToastRequested(message, ids, durationMs) {
            Toasts.showWithAction(message, qsTr("Undo"), ids, durationMs)
        }
    }

    Connections {
        target: Toasts
        function onActionTriggered(ids) {
            for (const id of ids)
                PendingDeletes.cancel(id)
        }
    }

    // The deferred delete committed above failed on the backend: un-hide the
    // row (it was never really deleted) and say why, rather than leaving it
    // hidden with no explanation until the app restarts.
    Connections {
        target: PipelineModel
        function onDeletePipelineFailed(id, message) {
            PendingDeletes.clearFailed(id)
            Toasts.showError(qsTr("Couldn't delete pipeline: %1").arg(message))
        }
    }

    // Sources and Destinations defer their delete through this same global
    // singleton (see SourceListView.qml), with the same failure handling.
    Connections {
        target: SourceModel
        function onDeleteSourceFailed(id, message) {
            PendingDeletes.clearFailed(id)
            Toasts.showError(qsTr("Couldn't delete source: %1").arg(message))
        }
    }

    Connections {
        target: DestinationModel
        function onDeleteDestinationFailed(id, message) {
            PendingDeletes.clearFailed(id)
            Toasts.showError(qsTr("Couldn't delete destination: %1").arg(message))
        }
    }

    /* ----- Sign-in gate -----
       Every route but the health check requires a valid session, so this
       blocks the entire shell (above every other overlay) whenever the
       active site has a configured node but no session yet. Coordinator
       mode is the exception: there's nothing to enter per-BE, so it pops
       the Coordinator sign-in dialog on top of the (still usable) shell
       instead of a full-screen gate. */
    readonly property var _activeClient: SiteManager.activeSiteId.length > 0
        ? SiteManager.clientForSite(SiteManager.activeSiteId) : null
    readonly property bool needsLogin: root._activeClient !== null && !root._activeClient.hasSession
    readonly property bool _activeSiteIsCoordinator: SiteManager.activeSiteCoordinatorUrl.length > 0

    LoginView {
        id: loginView
        objectName: "loginView"
        anchors.fill: parent
        z: 2000
        // First run signs in as one of its steps.
        // An untrusted server is ServerTrustView's, which lets Sites through.
        visible: root.needsLogin && !root._activeSiteIsCoordinator && !FirstRun.active
                 && !root._activeClient.trustBlocked
        siteName: SiteManager.activeSiteName
        client: root._activeClient
    }

    // Above the sign-in gate: a server that isn't trusted gets no password.
    ServerTrustView {
        objectName: "serverTrustView"
        anchors.fill: parent
        z: 2001
        visible: root._activeClient !== null && root._activeClient.trustBlocked
                 && !FirstRun.active && Shell.currentArea !== "sites"
        client: root._activeClient
    }

    CoordinatorLoginDialog {
        id: coordinatorSignInDialog
        objectName: "coordinatorSignInDialog"
    }

    // A layout that mixes sites: its sites, and signing in to them.
    LayoutSitesPopup {}
    LayoutSignInDialog {}

    // Switching profiles or quitting with unsaved changes.
    LeaveProfileDialog {}

    // Checks CoordinatorManager directly rather than SiteManager's active site:
    // SiteManager only learns about a Coordinator site via GET /me/sites, which
    // itself requires the Coordinator session that's missing here.
    function _firstUnsignedCoordinatorUrl() {
        const urls = CoordinatorManager.urls()
        for (let i = 0; i < urls.length; i++) {
            if (!CoordinatorManager.hasSession(urls[i]))
                return urls[i]
        }
        return ""
    }

    function _maybeShowCoordinatorSignIn() {
        const url = root._firstUnsignedCoordinatorUrl()
        if (url.length === 0)
            return
        coordinatorSignInDialog.coordinatorUrl = url
        coordinatorSignInDialog.client = CoordinatorManager.clientFor(url)
        // Deferred: opening a modal Popup during the initial component
        // construction pass (e.g. right from Component.onCompleted, before
        // the ApplicationWindow's Overlay has ever rendered a frame) shows
        // the dialog's content but silently drops its Overlay.modal dim.
        // Every other Popup.open() call in this app happens from a click
        // handler, after the window is already on screen.
        Qt.callLater(coordinatorSignInDialog.open)
    }

    Component.onCompleted: root._maybeShowCoordinatorSignIn()

    // countChanged/sessionsChanged fire on any connection add/remove or
    // sign-in/out; activeSiteChanged fires once SiteManager rebuilds after
    // either. Deliberately not re-checked on a plain dialog close/cancel,
    // or dismissing it would just reopen it immediately.
    Connections {
        target: CoordinatorManager
        function onCountChanged() { root._maybeShowCoordinatorSignIn() }
        function onSessionsChanged() { root._maybeShowCoordinatorSignIn() }
    }

    Connections {
        target: SiteManager
        function onActiveSiteChanged() { root._maybeShowCoordinatorSignIn() }
    }
}
