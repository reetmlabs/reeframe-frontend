// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtMultimedia

Item {
    id: root
    Accessible.role: Accessible.Grouping
    Accessible.name: root.accessibleName

    // What assistive tools read: the view model adds the site whenever the
    // badge shows ("Lobby, Depot East").
    property string accessibleName: cameraName
    property string cameraId: ""
    property string cameraName: ""
    property string cameraLocation: ""
    property string restreamUrl: ""
    property bool isRecording: false
    // A restream request for this tile is pending a retry, so an empty
    // restreamUrl still reads as "Connecting…" rather than "No live view".
    property bool awaitingRestream: false
    // A camera of a site other than the active one names its site here;
    // cameraId is then its camera key (site and camera).
    property string siteName: ""
    // That site isn't signed in: the tile says so and offers Sign in.
    property bool siteSignedOut: false
    // The site badge, empty when tiles don't show it.
    property string siteCode: ""
    property color siteColor: Theme.textTertiary
    // The tile's site's time zone when it differs from this computer's: the
    // timestamp is in it, with the zone after the time.
    property string timeZone: ""

    signal openFullScreen(string cameraId)
    // The live stream stopped delivering frames or failed, so its restream
    // should be requested again.
    signal liveStreamStalled()
    signal closeRequested(string cameraId)
    // The hover row's other actions and the tile's menu; the matrix acts on them.
    signal snapshotRequested()
    signal recordRequested()
    signal replayRequested()
    signal activated()
    signal menuRequested(Item anchor, real x, real y)

    property string connectionState: "idle"
    property string thumbnailUrl: ThumbnailCache.hasThumbnail(root.cameraId)
        ? ("file://" + ThumbnailCache.thumbnailPath(root.cameraId)) : ""

    property string currentTime: ""
    property string clockTime: ""
    // Selected in the grid: the action row stays visible.
    property bool selected: false

    // idle | resolving | ready | gap | error, only meaningful while
    // !TimelineController.isLive. The live sink below keeps its own
    // independent connectionState regardless of which one is on screen, so
    // switching back to live is instant rather than a fresh reconnect.
    readonly property string playbackState: playback.state

    // False while TimelineController's playback is scoped to a different
    // camera (see TimelineController::scopeCameraId). This tile then
    // stays live instead of following along.
    readonly property bool _inScope: TimelineController.scopeCameraId.length === 0
                                     || TimelineController.scopeCameraId === root.cameraId
    readonly property bool _showingLive: TimelineController.isLive || !root._inScope

    Connections {
        target: TimelineController
        function onIsLiveChanged() {
            // Reclaims this tile's live sink immediately rather than waiting
            // on FullCameraView's teardown to notify VideoSinkRegistry,
            // since that teardown can be deferred relative to this minimize
            // click.
            if (TimelineController.isLive)
                sink.setVideoOutput(videoOutput.videoSink)
        }
    }

    function captureThumbnail() {
        if (root.connectionState !== "connected" || root.cameraId.length === 0)
            return
        videoOutput.grabToImage(function(result) {
            result.saveToFile(ThumbnailCache.thumbnailPath(root.cameraId))
            ThumbnailCache.notifyUpdated(root.cameraId)
        })
    }

    onConnectionStateChanged: {
        if (root.connectionState === "connected")
            root.captureThumbnail()
    }

    onCameraIdChanged: {
        root.thumbnailUrl = ThumbnailCache.hasThumbnail(root.cameraId)
            ? ("file://" + ThumbnailCache.thumbnailPath(root.cameraId)) : ""
        root.syncSinkRegistration()
    }

    // Registers `sink` under the current cameraId so FullCameraView can
    // borrow this tile's already-open connection instead of starting a
    // second one when maximized, and reclaims it back (see the Connections
    // block below) once FullCameraView releases it.
    property string _registeredCameraId: ""
    function syncSinkRegistration() {
        if (root._registeredCameraId === root.cameraId)
            return
        if (root._registeredCameraId.length > 0)
            VideoSinkRegistry.unregisterSink(root._registeredCameraId, sink)
        root._registeredCameraId = root.cameraId
        if (root.cameraId.length > 0)
            VideoSinkRegistry.registerSink(root.cameraId, sink)
    }

    Connections {
        target: VideoSinkRegistry
        function onReleased(camId) {
            if (camId === root.cameraId)
                sink.setVideoOutput(videoOutput.videoSink)
        }
    }

    Connections {
        target: ThumbnailCache
        function onThumbnailUpdated(camId) {
            if (camId !== root.cameraId) return
            root.thumbnailUrl = ""
            root.thumbnailUrl = "file://" + ThumbnailCache.thumbnailPath(root.cameraId)
        }
    }

    Timer {
        interval: 60000
        running: root.connectionState === "connected"
        repeat: true
        onTriggered: root.captureThumbnail()
    }

    readonly property bool needsTimestamp: OverlayPrefs.slotTl === "timestamp"
        || OverlayPrefs.slotTc === "timestamp"
        || OverlayPrefs.slotTr === "timestamp"
        || OverlayPrefs.slotBl === "timestamp"
        || OverlayPrefs.slotBc === "timestamp"
        || OverlayPrefs.slotBr === "timestamp"

    // The name strip shows the time on every tile with a camera.
    Timer {
        interval: 1000
        running: root.cameraId.length > 0
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            root.clockTime = SiteFacts.clock(root.timeZone)
            if (root.needsTimestamp)
                root.currentTime = SiteFacts.timestamp(root.timeZone)
        }
    }

    function updateStream() {
        if (restreamUrl.length > 0) {
            root.connectionState = "connecting"
            sink.open(restreamUrl)
        } else {
            sink.close()
            root.connectionState = "idle"
        }
    }

    Component.onCompleted: {
        updateStream()
        syncSinkRegistration()
    }
    Component.onDestruction: {
        if (root._registeredCameraId.length > 0)
            VideoSinkRegistry.unregisterSink(root._registeredCameraId, sink)
        sink.close()
    }

    onRestreamUrlChanged: updateStream()

    /* ----- Video sink ----- */
    LiveVideoSink {
        id: sink
        objectName: "cameraTileLiveSink"
        onConnectedChanged: {
            if (connected)
                root.connectionState = "connected"
            else if (root.restreamUrl.length > 0)
                root.connectionState = "connecting"
            else
                root.connectionState = "idle"
        }
        // Errors also end in stalled(), so the tile keeps showing
        // "Connecting…" while a fresh restream is requested.
        onStalled: {
            root.connectionState = "connecting"
            root.liveStreamStalled()
        }
    }

    /* ----- What the tile shows ----- */
    CameraTileState {
        id: tileState
        cameraKey: root.cameraId
        live: root._showingLive
        streaming: sink.connected
        wantsStream: root.restreamUrl.length > 0 || root.awaitingRestream
        siteSignedOut: root.siteSignedOut
        siteName: root.siteName
        playbackState: root.playbackState
        instant: TimelineController.currentInstant
        width: root.width
    }

    /* ----- Video, edge to edge on black ----- */
    Rectangle {
        anchors.fill: parent
        color: Theme.bgVideo
    }

    // The last known picture, under the video until it plays.
    Image {
        anchors.fill: parent
        source: root.thumbnailUrl
        fillMode: Image.PreserveAspectCrop
        cache: false
        opacity: 0.5
    }

    VideoOutput {
        id: videoOutput
        objectName: "cameraTileLiveVideoOutput"
        anchors.fill: parent
        visible: root._showingLive
        // A lost stream keeps its last frame, dimmed.
        opacity: tileState.reconnecting ? 0.5 : 1
        Component.onCompleted: sink.setVideoOutput(videoOutput.videoSink)
    }

    VideoOutput {
        id: playbackVideoOutput
        objectName: "cameraTilePlaybackVideoOutput"
        anchors.fill: parent
        visible: !root._showingLive
    }

    RecordingPlayback {
        id: playback
        cameraId: root.cameraId
        videoSink: playbackVideoOutput.videoSink
        active: !root._showingLive
        instant: TimelineController.currentInstant
        playing: TimelineController.isPlaying
        rate: TimelineController.speed
    }

    /* ----- A state in the middle instead of video ----- */
    Rectangle {
        objectName: "cameraTileState"
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.6)
        visible: tileState.showsState
        Accessible.role: Accessible.StaticText
        Accessible.name: tileState.title

        Column {
            anchors.centerIn: parent
            width: parent.width - Theme.spaceM * 2
            spacing: Theme.spaceS

            TblIcon {
                anchors.horizontalCenter: parent.horizontalCenter
                source: "qrc:/tb/" + tileState.icon + ".svg"
                size: 20
                color: "white"
            }
            Text {
                width: parent.width
                visible: !tileState.compact
                horizontalAlignment: Text.AlignHCenter
                text: tileState.title
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                font.pixelSize: Theme.fontS
                color: "white"
            }
            ToolbarButton {
                objectName: "cameraTileSignInButton"
                anchors.horizontalCenter: parent.horizontalCenter
                visible: tileState.offersSignIn
                text: qsTr("Sign in")
                Accessible.name: tileState.title
                showText: !tileState.compact
                iconName: "lock"
                onClicked: LayoutSites.openSignIn()
            }
        }
    }

    /* ----- Overlay fields chosen in Settings ----- */
    CameraTileOverlay {
        anchors { fill: parent; topMargin: 28; bottomMargin: nameStrip.height }
        visible: OverlayPrefs.excludedCameras.indexOf(root.cameraId) === -1
        textTL: OverlayPrefs.slotTl === "timestamp" ? root.currentTime
              : OverlayPrefs.slotTl === "location"  ? root.cameraLocation
              : OverlayPrefs.slotTl === "custom"    ? OverlayPrefs.customTl : ""
        textTC: OverlayPrefs.slotTc === "timestamp" ? root.currentTime
              : OverlayPrefs.slotTc === "location"  ? root.cameraLocation
              : OverlayPrefs.slotTc === "custom"    ? OverlayPrefs.customTc : ""
        textTR: OverlayPrefs.slotTr === "timestamp" ? root.currentTime
              : OverlayPrefs.slotTr === "location"  ? root.cameraLocation
              : OverlayPrefs.slotTr === "custom"    ? OverlayPrefs.customTr : ""
        textBL: OverlayPrefs.slotBl === "timestamp" ? root.currentTime
              : OverlayPrefs.slotBl === "location"  ? root.cameraLocation
              : OverlayPrefs.slotBl === "custom"    ? OverlayPrefs.customBl : ""
        textBC: OverlayPrefs.slotBc === "timestamp" ? root.currentTime
              : OverlayPrefs.slotBc === "location"  ? root.cameraLocation
              : OverlayPrefs.slotBc === "custom"    ? OverlayPrefs.customBc : ""
        textBR: OverlayPrefs.slotBr === "timestamp" ? root.currentTime
              : OverlayPrefs.slotBr === "location"  ? root.cameraLocation
              : OverlayPrefs.slotBr === "custom"    ? OverlayPrefs.customBr : ""
        fontSize: OverlayPrefs.fontSize
        textColor: OverlayPrefs.textColor
        bgOpacity: OverlayPrefs.bgOpacity
    }

    /* ----- Status marks, top left ----- */
    Row {
        objectName: "cameraTileMarks"
        anchors { left: parent.left; top: parent.top; margins: Theme.spaceS }
        spacing: Theme.spaceXs

        SiteBadge {
            objectName: "tileSiteBadge"
            visible: root.siteCode.length > 0
            code: root.siteCode
            swatch: root.siteColor
            size: 16
        }
        Rectangle {
            objectName: "cameraTileRecordingMark"
            visible: root.isRecording
            width: 16; height: 16
            radius: Theme.radiusS
            color: Qt.rgba(0, 0, 0, 0.6)
            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr("Recording")
            Rectangle {
                anchors.centerIn: parent
                width: 8; height: 8; radius: 4
                color: Theme.danger
            }
        }
        TileMark {
            objectName: "cameraTilePlaybackMark"
            visible: tileState.playbackTime.length > 0
            iconName: "history"
            text: tileState.playbackTime
        }
        // WebRTC didn't connect, so the restream plays; next time WebRTC
        // is tried again.
        TileMark {
            id: transportMark
            objectName: "cameraTileTransportMark"
            visible: sink.transportNote.length > 0
            iconName: "route"
            text: qsTr("RTSP")
            Accessible.name: sink.transportNote
            HoverHandler { id: transportHover }
            UiToolTip {
                visible: transportHover.hovered
                text: sink.transportNote
            }
        }
        TileMark {
            objectName: "cameraTileReconnectingMark"
            visible: tileState.reconnecting
            iconName: "alert-triangle"
            text: tileState.title
            textColor: Theme.warning
        }
    }

    /* ----- Actions, top right, on hover or selection ----- */
    HoverHandler { id: hover }

    Rectangle {
        objectName: "cameraTileActions"
        anchors { right: parent.right; top: parent.top; margins: Theme.spaceS }
        width: actions.implicitWidth + 4
        height: actions.implicitHeight + 4
        radius: Theme.radiusS
        color: Qt.rgba(0, 0, 0, 0.6)
        visible: hover.hovered || root.selected

        Row {
            id: actions
            anchors.centerIn: parent

            TileActionButton {
                objectName: "expandButton"
                visible: OverlayPrefs.headerShowExpand
                text: qsTr("Enlarge")
                iconName: "arrows-maximize"
                onClicked: root.openFullScreen(root.cameraId)
            }
            TileActionButton {
                objectName: "snapshotButton"
                visible: !tileState.compact && root.cameraId.length > 0
                text: qsTr("Snapshot")
                iconName: "camera"
                onClicked: root.snapshotRequested()
            }
            TileActionButton {
                objectName: "recordButton"
                visible: !tileState.compact && root.cameraId.length > 0
                text: root.isRecording ? qsTr("Stop recording") : qsTr("Start recording")
                iconName: root.isRecording ? "player-stop" : "player-record"
                active: root.isRecording
                onClicked: root.recordRequested()
            }
            TileActionButton {
                objectName: "replayButton"
                visible: !tileState.compact && root.cameraId.length > 0
                text: qsTr("Replay last 30 seconds")
                iconName: "rewind-backward-30"
                onClicked: root.replayRequested()
            }
            TileActionButton {
                id: moreButton
                objectName: "tileMoreButton"
                visible: root.cameraId.length > 0
                text: qsTr("More actions")
                iconName: "dots"
                onClicked: root.menuRequested(moreButton, 0, moreButton.height)
            }
            TileActionButton {
                objectName: "closeButton"
                visible: OverlayPrefs.headerShowClose
                text: qsTr("Close")
                iconName: "x"
                onClicked: root.closeRequested(root.cameraId)
            }
        }
    }

    /* ----- Name strip, bottom ----- */
    Rectangle {
        id: nameStrip
        objectName: "cameraTileNameStrip"
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        visible: AppPrefs.nameStrip
        height: visible ? 20 : 0
        color: Qt.rgba(0, 0, 0, 0.45)

        Text {
            anchors { left: parent.left; right: stripTime.left; leftMargin: Theme.spaceS
                      rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
            // Another site's camera names its site.
            text: root.siteName.length > 0 ? qsTr("%1 · %2").arg(root.cameraName).arg(root.siteName)
                                           : root.cameraName
            elide: Text.ElideRight
            font.pixelSize: Theme.fontXs
            color: "white"
        }
        Text {
            id: stripTime
            anchors { right: parent.right; rightMargin: Theme.spaceS; verticalCenter: parent.verticalCenter }
            visible: !tileState.compact
            text: tileState.playbackTime.length > 0 ? tileState.playbackTime : root.clockTime
            font.pixelSize: Theme.fontXs
            font.features: { "tnum": 1 }
            color: "white"
        }
    }

    /* ----- Click makes it the current tile; double-click enlarges;
       right-click opens its menu ----- */
    TapHandler {
        onTapped: root.activated()
        onDoubleTapped: root.openFullScreen(root.cameraId)
    }
    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: (eventPoint) => {
            root.activated()
            root.menuRequested(root, eventPoint.position.x, eventPoint.position.y)
        }
    }
}
