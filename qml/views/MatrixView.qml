// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes

Item {
    id: root

    /* MatrixView sits outside the overlay StackView (see App.qml), so
       CameraTile's fullscreen request is bubbled up via signal instead of
       StackView.view, which would resolve to null here. */
    signal requestFullScreen(var params)

    // Clicking a tile selects its camera in CameraPanel's list (and, through
    // that panel's own selectedCameraId, whatever else is synced to it,
    // e.g. RecordingsPanel loading that camera's recordings). Bubbled up via
    // signal for the same StackView-scoping reason as requestFullScreen
    // above: CameraPanel lives outside this view entirely.
    signal cameraTileSelected(string cameraId, string cameraName)

    // Set by App.qml from CameraPanel.selectedCameraId, so a tile can show
    // itself as selected when the same camera is selected from the list.
    // This is the reverse direction of cameraTileSelected above.
    property string selectedCameraId: ""

    // The matrix it shows: the profile's own, or one of its extra matrices
    // in a floating window.
    property TileLayoutModel layout: TileLayoutModel
    // Only the matrix in the focused window answers the tile keys.
    property bool active: true
    // The site bands belong to the main window's matrix.
    property bool showBands: true

    /* ----- Mixed grid: the testing label and the inline refusal ----- */
    MixedGridBand {
        id: mixedGridBand
        objectName: "mixedGridBand"
        visible: root.showBands
        anchors { left: parent.left; right: parent.right; top: parent.top }
    }

    SiteBanners {
        id: siteBanners
        objectName: "siteBanners"
        visible: root.showBands
        anchors { left: parent.left; right: parent.right; top: mixedGridBand.bottom }
    }

    /* ----- Grid ----- */
    Item {
        id: gridArea
        objectName: "matrixGridArea"
        Accessible.role: Accessible.Grouping
        Accessible.name: qsTr("Camera matrix")
        clip: true
        anchors { left: parent.left; right: parent.right; top: siteBanners.bottom; bottom: parent.bottom }

        // Target row height a lightly-occupied grid settles on. Keeps rows a
        // sane size on a short window instead of always cramming into at
        // least 3 rows regardless of how little vertical space exists.
        // The gaps between tiles.
        Rectangle {
            anchors.fill: parent
            color: Theme.bgApp
        }

        // Grows to fit the ghost row during a drag, so the ghost and the
        // dragged tile are never clipped.
        readonly property real rowHeight: tiles.rowHeight(width, height, _dragActive
            ? Math.max(root.layout.maxOccupiedRow, _ghostRow) : root.layout.maxOccupiedRow,
            root.layout.columns, root.layout.rows)
        // A template's 16:9 cells sit in the middle of the area.
        readonly property real colWidth: tiles.columnWidth(width, rowHeight,
            root.layout.columns, root.layout.rows)
        readonly property real originX: Math.max(0, (width - colWidth * root.layout.columns) / 2)
        readonly property real originY: root.layout.rows > 0
            ? Math.max(0, (height - rowHeight * root.layout.rows) / 2) : 0

        property bool _dragActive: false
        property int  _dragOrigCol: 0
        property int  _dragOrigRow: 0
        property int  _ghostCol: 0
        property int  _ghostRow: 0
        property int  _ghostColSpan: 1
        property int  _ghostRowSpan: 1

        /* Empty state: no site connected at all. Profiles belong to a site
           (see TileLayoutModel::createProfile), so there is nothing to
           create yet. */
        EmptyState {
            objectName: "matrixNoSiteEmptyState"
            anchors.centerIn: parent
            visible: root.layout.activeSiteId.length === 0
            icon: "qrc:/tb/layout-grid.svg"
            title: qsTr("No site connected")
            message: qsTr("Connect a site to start building a camera view.")
        }

        /* Empty state: a site is connected but has no profile (its
           auto-created default was deleted and nothing replaced it). */
        EmptyState {
            objectName: "matrixNoProfileEmptyState"
            anchors.centerIn: parent
            visible: root.layout.maxOccupiedRow < 0 && root.layout.activeSiteId.length > 0
                     && root.layout.activeProfileId.length === 0
            icon: "qrc:/tb/layout-grid.svg"
            title: qsTr("No profile selected")
            message: qsTr("Create a tile profile to start building a camera view.")
            actionText: qsTr("+ New Profile")
            onActionClicked: LiveLayout.requestCreate()
        }

        EmptyState {
            anchors.centerIn: parent
            visible: root.layout.maxOccupiedRow < 0 && root.layout.activeProfileId.length > 0
            icon: "qrc:/tb/camera-filled.svg"
            title: qsTr("No cameras added")
            message: qsTr("Use the camera panel to add cameras to this view.")
            actionText: OverlayPrefs.cameraPanelOpen ? "" : qsTr("Open Camera Panel")
            onActionClicked: OverlayPrefs.cameraPanelOpen = true
        }

        /* Drop target for an "empty space" drop, i.e. not over an existing
           tile's own DropArea below, which takes priority since tiles paint
           on top of this one. Creates a new tile and assigns the dragged
           camera to it. */
        DropArea {
            id: gridDropArea
            objectName: "gridDropArea"
            anchors.fill: parent
            keys: ["cameraId"]
            onDropped: (drop) => {
                // Read the camera id from DragSession rather than
                // drop.getDataAsString("cameraId"): Drag.mimeData set on
                // the ghost in App.qml never actually reaches the drop
                // event here (DropArea sees an empty formats list even
                // though the ghost's own Drag.mimeData reads back
                // correctly right up to the drop). DragSession is the
                // reliable channel; see DragSession.qml.
                tiles.dropOnGrid(DragSession.cameraId, drop.x - gridArea.originX,
                                 drop.y - gridArea.originY, gridArea.colWidth,
                                 gridArea.rowHeight, DragSession.siteId)
            }
        }

        Repeater {
            id: tileRepeater
            model: MatrixViewModel {
                id: tiles
                tileLayout: root.layout
                cameras: CameraModel
                siteCameras: SiteCameras
                multiSite: MultiSite
                siteFacts: SiteFacts
                siteBadgeMode: OverlayPrefs.siteBadge
            }

            delegate: Item {
                id: tile
                objectName: "matrixTile_" + tileId
                required property string tileId
                required property int tileCol
                required property int tileRow
                required property int tileColSpan
                required property int tileRowSpan
                required property string tileCameraId
                required property bool tileHasCamera
                required property string tileCameraName
                required property string tileCameraLocation
                required property bool tileCameraRecording
                required property string tileRestreamUrl
                required property bool tileAwaitingRestream
                required property string tileSiteId
                required property bool tileOtherSite
                required property string tileSiteName
                required property string tileCameraKey
                required property bool tileSiteSignedOut
                required property string tileSiteCode
                required property color tileSiteColor
                required property bool tileShowSiteBadge
                required property string tileTimeZone
                required property string tileAccessibleName

                /* Committed (model) position */
                readonly property real baseX: gridArea.originX + tileCol * gridArea.colWidth
                readonly property real baseY: gridArea.originY + tileRow * gridArea.rowHeight

                x: baseX + (dragHandler.active ? dragHandler.activeTranslation.x : 0)
                y: baseY + (dragHandler.active ? dragHandler.activeTranslation.y : 0)
                width: Math.max(1, tileColSpan + resizeColDelta) * gridArea.colWidth
                height: Math.max(1, tileRowSpan + resizeRowDelta) * gridArea.rowHeight
                z: dragHandler.active ? 10 : 0

                /* Snapped drop-target grid cell */
                readonly property int snappedCol: Math.max(0, Math.min(root.layout.columns - 1,
                    Math.round((tile.x - gridArea.originX) / gridArea.colWidth)))
                readonly property int snappedRow: Math.max(0,
                    Math.round((tile.y - gridArea.originY) / gridArea.rowHeight))

                /* Last valid snap saved during drag.
                   snappedCol/Row re-evaluate to tileCol/tileRow the instant
                   dragHandler.active becomes false (because tile.x snaps to baseX),
                   so onActiveChanged cannot read them directly. */
                property int _snapCol: tileCol
                property int _snapRow: tileRow
                onSnappedColChanged: {
                    if (dragHandler.active) {
                        _snapCol = snappedCol
                        gridArea._ghostCol = snappedCol
                    }
                }
                onSnappedRowChanged: {
                    if (dragHandler.active) {
                        _snapRow = snappedRow
                        gridArea._ghostRow = snappedRow
                    }
                }

                /* Live resize deltas (integer columns / rows added vs. committed span) */
                property int resizeColDelta: 0
                property int resizeRowDelta: 0
                readonly property bool resizeActive: rightHandle.pressed || bottomHandle.pressed
                    || cornerHandle.pressed

                readonly property bool isSelected: tile.tileHasCamera && !tile.tileOtherSite
                    && tile.tileCameraId === root.selectedCameraId

                // The matrix never animates.
                opacity: dragHandler.active ? 0.82 : 1.0

                /* Black tile, inset 1 px so neighbours are 2 px apart */
                Rectangle {
                    anchors { fill: parent; margins: 1 }
                    color: Theme.bgVideo
                }

                /* An empty tile is a drop target */
                Item {
                    objectName: "matrixEmptyTile"
                    anchors { fill: parent; margins: 1 }
                    visible: !tile.tileHasCamera
                    Accessible.role: Accessible.StaticText
                    Accessible.name: emptyText.text

                    Shape {
                        anchors.fill: parent
                        ShapePath {
                            strokeColor: Theme.borderStrong
                            strokeWidth: 1
                            strokeStyle: ShapePath.DashLine
                            dashPattern: [4, 4]
                            fillColor: "transparent"
                            startX: 0.5; startY: 0.5
                            PathLine { x: tile.width - 2.5; y: 0.5 }
                            PathLine { x: tile.width - 2.5; y: tile.height - 2.5 }
                            PathLine { x: 0.5; y: tile.height - 2.5 }
                            PathLine { x: 0.5; y: 0.5 }
                        }
                    }
                    Column {
                        anchors.centerIn: parent
                        width: parent.width - Theme.spaceM * 2
                        spacing: Theme.spaceS
                        TblIcon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            source: "qrc:/tb/plus.svg"
                            size: 20
                            color: Theme.textTertiary
                        }
                        Text {
                            id: emptyText
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: qsTr("Drag a camera here")
                            elide: Text.ElideRight
                            font.pixelSize: Theme.fontS
                            color: Theme.textTertiary
                        }
                    }
                }

                /* Selecting a tile mirrors selecting its camera in
                   CameraPanel's list, including whatever else is synced to
                   that selection there (e.g. RecordingsPanel's auto-loaded
                   camera). A plain TapHandler (onTapped only, no
                   onDoubleTapped) coexists with dragHandler below the same
                   way CameraPanel's own row selection coexists with its
                   drag handler: it only commits below dragHandler's own
                   move threshold, so a real drag never also selects. */
                TapHandler {
                    // The camera list and recordings follow the active site.
                    enabled: tile.tileHasCamera && !tile.tileOtherSite
                    onTapped: root.cameraTileSelected(tile.tileCameraId, tile.tileCameraName)
                }

                /* Drop target: assign a dragged camera to this specific tile.
                   A camera already assigned to any tile cannot be dropped
                   anywhere (including onto a different tile, or back onto
                   its own). It must be removed from its current tile first. */
                DropArea {
                    id: tileDropArea
                    anchors.fill: parent
                    keys: ["cameraId"]
                    onDropped: (drop) => {
                        // See gridDropArea's onDropped above for why this
                        // reads DragSession instead of drop.getDataAsString.
                        tiles.dropOnTile(tile.tileId, DragSession.cameraId, DragSession.siteId)
                    }
                }

                /* Camera stream */
                CameraTile {
                    objectName: "matrixTileCameraStream"
                    anchors { fill: parent; margins: 1 }
                    selected: tile.isSelected
                    visible: tile.tileHasCamera
                    // tileCameraId is TileLayoutModel's own record, so it stays
                    // set while CameraModel is still loading the camera's data.
                    // Camera ids repeat across sites: the key names another
                    // site's camera with its site, for video, snapshots,
                    // recordings and the enlarged view.
                    cameraId: tile.tileCameraKey
                    cameraName: tile.tileCameraName
                    cameraLocation: tile.tileCameraLocation
                    restreamUrl: tile.tileRestreamUrl
                    isRecording: tile.tileCameraRecording
                    awaitingRestream: tile.tileAwaitingRestream
                    siteName: tile.tileOtherSite ? tile.tileSiteName : ""
                    siteSignedOut: tile.tileSiteSignedOut
                    siteCode: tile.tileShowSiteBadge ? tile.tileSiteCode : ""
                    siteColor: tile.tileSiteColor
                    timeZone: tile.tileTimeZone
                    accessibleName: tile.tileAccessibleName
                    onLiveStreamStalled: tiles.restartStream(tile.tileId)
                    onOpenFullScreen: tileActions.enlarge(tile.tileId)
                    onCloseRequested: tileActions.remove(tile.tileId)
                    onSnapshotRequested: tileActions.snapshot(tile.tileId)
                    onRecordRequested: tileActions.toggleRecording(tile.tileId)
                    onReplayRequested: tileActions.replay(tile.tileId)
                    onActivated: tileActions.currentTileId = tile.tileId
                    onMenuRequested: (anchor, x, y) => {
                        tileActions.currentTileId = tile.tileId
                        tileMenu.popup(anchor, x, y)
                    }
                }

                /* Selection highlight. Same "separate layer above
                   CameraTile" reasoning as the drop highlight below: a
                   border on the background Rectangle underneath would be
                   entirely hidden behind CameraTile's video content. */
                Rectangle {
                    anchors { fill: parent; margins: 1 }
                    color: "transparent"
                    visible: tile.isSelected
                    border.width: 2
                    border.color: Theme.accent
                }

                /* Drop highlight: a separate layer painted above CameraTile.
                   The video content fills the same bounds as the background
                   Rectangle above and would otherwise hide its border. */
                Rectangle {
                    anchors { fill: parent; margins: 1 }
                    color: "transparent"
                    visible: tileDropArea.containsDrag
                    border.width: 2
                    border.color: root.layout.hasCameraAssigned(DragSession.cameraId, DragSession.siteId)
                        ? Theme.error : Theme.accent
                }

                /* Right-edge resize handle */
                MouseArea {
                    id: rightHandle
                    objectName: "resizeHandleRight_" + tile.tileId
                    enabled: LiveLayout.editMode
                    anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
                    width: 6
                    hoverEnabled: true
                    cursorShape: Qt.SizeHorCursor

                    property real pressGlobalX: 0
                    property int  pressColSpan: 0

                    onPressed: (mouse) => {
                        pressGlobalX = mapToItem(gridArea, mouseX, 0).x
                        pressColSpan = tile.tileColSpan
                    }
                    // Commits on every move rather than tracking a local
                    // delta and committing once on release: TileLayoutModel
                    // pushes any tile(s) in the way out of it live (see
                    // TileLayoutModel::growColSpanWithPush), so the pushed
                    // neighbor's tileCol updates and slides over immediately
                    // as this tile grows, not just once the drag ends. Also
                    // gives the grid-edge clamp free visual feedback: the
                    // tile simply stops growing once resizeTile can't apply
                    // the full requested span.
                    onPositionChanged: (mouse) => {
                        if (!pressed) return
                        const cur = mapToItem(gridArea, mouseX, 0).x
                        const delta = Math.round((cur - pressGlobalX) / gridArea.colWidth)
                        const newSpan = Math.max(1, pressColSpan + delta)
                        root.layout.resizeTile(tile.tileId, newSpan, tile.tileRowSpan)
                    }

                    /* Subtle accent line on hover / press */
                    Rectangle {
                        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
                        width: 2
                        color: rightHandle.pressed         ? Theme.accent
                             : rightHandle.containsMouse   ? Theme.border
                             :                               "transparent"
                    }
                }

                /* Bottom-edge resize handle */
                MouseArea {
                    id: bottomHandle
                    objectName: "resizeHandleBottom_" + tile.tileId
                    enabled: LiveLayout.editMode
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                    height: 6
                    hoverEnabled: true
                    cursorShape: Qt.SizeVerCursor

                    property real pressGlobalY: 0
                    property int  pressRowSpan: 0

                    onPressed: (mouse) => {
                        pressGlobalY = mapToItem(gridArea, 0, mouseY).y
                        pressRowSpan = tile.tileRowSpan
                    }
                    onPositionChanged: (mouse) => {
                        if (!pressed) return
                        const cur = mapToItem(gridArea, 0, mouseY).y
                        const delta = Math.round((cur - pressGlobalY) / gridArea.rowHeight)
                        const newSpan = Math.max(1, pressRowSpan + delta)
                        tile.resizeRowDelta = newSpan - tile.tileRowSpan
                    }
                    onReleased: {
                        const newSpan = tile.tileRowSpan + tile.resizeRowDelta
                        tile.resizeRowDelta = 0
                        root.layout.resizeTile(tile.tileId, tile.tileColSpan, newSpan)
                    }

                    /* Subtle accent line on hover / press */
                    Rectangle {
                        anchors { bottom: parent.bottom; left: parent.left; right: parent.right }
                        height: 2
                        color: bottomHandle.pressed         ? Theme.accent
                             : bottomHandle.containsMouse   ? Theme.border
                             :                                "transparent"
                    }
                }

                /* Bottom-right corner resize handle (diagonal, both axes at once) */
                MouseArea {
                    id: cornerHandle
                    objectName: "resizeHandleCorner_" + tile.tileId
                    enabled: LiveLayout.editMode
                    anchors { right: parent.right; bottom: parent.bottom }
                    width: 10
                    height: 10
                    hoverEnabled: true
                    cursorShape: Qt.SizeFDiagCursor
                    z: 1

                    property real pressGlobalX: 0
                    property real pressGlobalY: 0
                    property int  pressColSpan: 0
                    property int  pressRowSpan: 0

                    onPressed: (mouse) => {
                        const p = mapToItem(gridArea, mouseX, mouseY)
                        pressGlobalX = p.x
                        pressGlobalY = p.y
                        pressColSpan = tile.tileColSpan
                        pressRowSpan = tile.tileRowSpan
                    }
                    onPositionChanged: (mouse) => {
                        if (!pressed) return
                        const p = mapToItem(gridArea, mouseX, mouseY)
                        const colDelta = Math.round((p.x - pressGlobalX) / gridArea.colWidth)
                        const rowDelta = Math.round((p.y - pressGlobalY) / gridArea.rowHeight)
                        const newColSpan = Math.max(1,
                            Math.min(8 - tile.tileCol, pressColSpan + colDelta))
                        const newRowSpan = Math.max(1, pressRowSpan + rowDelta)
                        tile.resizeColDelta = newColSpan - tile.tileColSpan
                        tile.resizeRowDelta = newRowSpan - tile.tileRowSpan
                    }
                    onReleased: {
                        const newColSpan = tile.tileColSpan + tile.resizeColDelta
                        const newRowSpan = tile.tileRowSpan + tile.resizeRowDelta
                        tile.resizeColDelta = 0
                        tile.resizeRowDelta = 0
                        root.layout.resizeTile(tile.tileId, newColSpan, newRowSpan)
                    }

                    /* Subtle accent corner mark on hover / press */
                    Rectangle {
                        anchors { right: parent.right; bottom: parent.bottom }
                        width: 6
                        height: 2
                        color: cornerHandle.pressed         ? Theme.accent
                             : cornerHandle.containsMouse   ? Theme.border
                             :                                "transparent"
                    }
                    Rectangle {
                        anchors { right: parent.right; bottom: parent.bottom }
                        width: 2
                        height: 6
                        color: cornerHandle.pressed         ? Theme.accent
                             : cornerHandle.containsMouse   ? Theme.border
                             :                                "transparent"
                    }
                }

                /* Drag handler, disabled while a resize handle is active.
                   CanTakeOverFromItems is excluded so the handler cannot steal
                   the implicit grab from the resize MouseAreas mid-drag. */
                DragHandler {
                    id: dragHandler
                    target: null
                    // Tiles move only in edit mode (E).
                    enabled: LiveLayout.editMode && !tile.resizeActive
                    grabPermissions: PointerHandler.CanTakeOverFromHandlersOfSameType
                        | PointerHandler.CanTakeOverFromHandlersOfDifferentType
                        | PointerHandler.ApprovesTakeOverByAnything
                    onActiveChanged: {
                        if (active) {
                            tile._snapCol = tile.tileCol
                            tile._snapRow = tile.tileRow
                            gridArea._dragActive = true
                            gridArea._dragOrigCol = tile.tileCol
                            gridArea._dragOrigRow = tile.tileRow
                            gridArea._ghostCol = tile.tileCol
                            gridArea._ghostRow = tile.tileRow
                            gridArea._ghostColSpan = tile.tileColSpan
                            gridArea._ghostRowSpan = tile.tileRowSpan
                        } else {
                            gridArea._dragActive = false
                            root.layout.moveOrSwap(tile.tileId, tile._snapCol, tile._snapRow)
                        }
                    }
                }
            }
        }

        /* Drop-target ghost at gridArea level so it renders above all tile content */
        Rectangle {
            visible: gridArea._dragActive
                && (gridArea._ghostCol !== gridArea._dragOrigCol
                    || gridArea._ghostRow !== gridArea._dragOrigRow)
            x: gridArea.originX + gridArea._ghostCol * gridArea.colWidth
            y: gridArea.originY + gridArea._ghostRow * gridArea.rowHeight
            width: gridArea._ghostColSpan * gridArea.colWidth
            height: gridArea._ghostRowSpan * gridArea.rowHeight
            z: 20
            color: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, 0.18)
            border.color: Theme.accent
            border.width: 2
            radius: Theme.radiusS
        }

        /* Camera-drop highlight for empty grid space. Mirrors the per-tile
           highlight in the Repeater delegate above. */
        Rectangle {
            anchors.fill: parent
            z: 20
            color: "transparent"
            visible: gridDropArea.containsDrag
            border.width: 2
            border.color: root.layout.hasCameraAssigned(DragSession.cameraId, DragSession.siteId)
                ? Theme.error : Theme.accent
        }
    }

    /* ----- What a tile's actions and the tile keys do ----- */
    TileActions {
        id: tileActions
        tiles: tiles
        active: root.active
        onFullScreenRequested: (params) => root.requestFullScreen(params)
    }

    /* ----- The tile menu: one for every tile, on the current one ----- */
    UiMenu {
        id: tileMenu
        objectName: "tileMenu"

        CommandMenuItem { commandId: "tile.enlarge" }
        CommandMenuItem { commandId: "tile.window" }
        CommandMenuItem { commandId: "tile.snapshot" }
        UiMenuItem {
            text: tileActions.currentRecording ? qsTr("Stop recording") : qsTr("Start recording")
            iconName: tileActions.currentRecording ? "player-stop" : "player-record"
            shortcut: "R"
            onTriggered: tileActions.toggleRecording(tileActions.currentTileId)
        }
        UiMenuItem {
            text: qsTr("Replay last 30 seconds")
            iconName: "rewind-backward-30"
            onTriggered: tileActions.replay(tileActions.currentTileId)
        }
        CommandMenuItem { commandId: "tile.live" }
        UiMenuItem {
            text: qsTr("Show in Search")
            iconName: "search"
            enabled: false
            disabledReason: qsTr("Search comes in a later version")
        }
        UiMenuSeparator {}
        UiMenuItem {
            text: qsTr("Camera settings…")
            iconName: "settings"
            enabled: false
            disabledReason: qsTr("Camera settings come in a later version")
        }
        CommandMenuItem { commandId: "tile.remove"; danger: true }
    }
}
