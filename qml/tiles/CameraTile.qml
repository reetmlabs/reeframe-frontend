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
    property string playbackState: "idle"
    property real _pendingOffsetMs: 0
    property bool _awaitingSeek: false
    // Which recording attachAuthenticatedPlayback() last attached. A seek
    // within the same recording only needs playbackPlayer.setPosition(),
    // not a full source reload (see onPlaybackResolved below).
    property string _currentRecordingId: ""

    // The instant startPlaybackAt() most recently asked resolvePlayback()
    // for. A rapid seek can have an older response arrive after a newer
    // one, so responses are only accepted if they still match this.
    property string _lastRequestedInstant: ""

    // False while TimelineController's playback is scoped to a different
    // camera (see TimelineController::scopeCameraId). This tile then
    // stays live instead of following along.
    readonly property bool _inScope: TimelineController.scopeCameraId.length === 0
                                     || TimelineController.scopeCameraId === root.cameraId
    readonly property bool _showingLive: TimelineController.isLive || !root._inScope

    function startPlaybackAt(instant) {
        if (root.cameraId.length === 0)
            return
        root.playbackState = "resolving"
        root._lastRequestedInstant = instant
        RecordingModel.resolvePlayback(root.cameraId, instant)
    }

    Connections {
        target: TimelineController
        function onIsLiveChanged() {
            if (TimelineController.isLive) {
                playbackPlayer.stop()
                root.playbackState = "idle"
                root._currentRecordingId = ""
                // Reclaims this tile's live sink immediately rather than
                // waiting on FullCameraView's teardown to notify
                // VideoSinkRegistry, since that teardown can be deferred
                // relative to this minimize click.
                sink.setVideoOutput(videoOutput.videoSink)
            } else if (root._inScope)
                root.startPlaybackAt(TimelineController.currentInstant)
        }
        function onCurrentInstantChanged() {
            if (!TimelineController.isLive && root._inScope)
                root.startPlaybackAt(TimelineController.currentInstant)
        }
        function onScopeCameraIdChanged() {
            if (TimelineController.isLive)
                return
            if (root._inScope)
                root.startPlaybackAt(TimelineController.currentInstant)
            else {
                playbackPlayer.stop()
                root.playbackState = "idle"
                root._currentRecordingId = ""
            }
        }
        function onIsPlayingChanged() {
            if (TimelineController.isLive || !root._inScope)
                return
            if (TimelineController.isPlaying)
                playbackPlayer.play()
            else
                playbackPlayer.pause()
        }
    }

    Connections {
        target: RecordingModel
        function onPlaybackResolved(camId, recordingId, streamUrl, offsetSecs, at) {
            if (camId !== root.cameraId || at !== root._lastRequestedInstant) return
            root.playbackState = "ready"
            if (recordingId === root._currentRecordingId) {
                // Same recording, so just move the playhead. Guarded against
                // an offsetSecs beyond the media's actual duration, which
                // would silently stop playback with a black picture.
                const targetMs = offsetSecs * 1000
                if (playbackPlayer.duration > 0 && targetMs > playbackPlayer.duration) {
                    root.playbackState = "gap"
                    return
                }
                playbackPlayer.setPosition(targetMs)
                if (TimelineController.isPlaying)
                    playbackPlayer.play()
                return
            }
            root._currentRecordingId = recordingId
            root._pendingOffsetMs = offsetSecs * 1000
            root._awaitingSeek = true
            // Stop before swapping sources: setSourceDevice() on an
            // actively-playing pipeline leaves the picture black.
            playbackPlayer.stop()
            // streamUrl is a Bearer-authenticated backend path, not a
            // directly-playable URL (see RecordingModel::attachAuthenticatedPlayback()).
            RecordingModel.attachAuthenticatedPlayback(playbackPlayer, streamUrl, root.cameraId)
        }
        function onPlaybackGap(camId, nearestBefore, nearestAfter, at) {
            if (camId !== root.cameraId || at !== root._lastRequestedInstant) return
            root.playbackState = "gap"
        }
        function onPlaybackFailed(camId, message, at) {
            if (camId !== root.cameraId || at !== root._lastRequestedInstant) return
            root.playbackState = "error"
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
        if (!TimelineController.isLive)
            root.startPlaybackAt(TimelineController.currentInstant)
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

    MediaPlayer {
        id: playbackPlayer
        videoOutput: playbackVideoOutput
        playbackRate: TimelineController.speed

        onMediaStatusChanged: {
            if (!root._awaitingSeek)
                return
            if (mediaStatus === MediaPlayer.LoadedMedia || mediaStatus === MediaPlayer.BufferedMedia) {
                root._awaitingSeek = false
                // See the same-recording branch above for why this guard exists.
                if (playbackPlayer.duration > 0 && root._pendingOffsetMs > playbackPlayer.duration) {
                    root.playbackState = "gap"
                    return
                }
                playbackPlayer.setPosition(root._pendingOffsetMs)
                if (TimelineController.isPlaying)
                    playbackPlayer.play()
            }
        }

        onErrorOccurred: (error, errorString) => { root.playbackState = "error" }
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
                objectName: "recordButton"
                visible: !tileState.compact && root.cameraId.length > 0
                text: root.isRecording ? qsTr("Stop recording") : qsTr("Start recording")
                iconName: root.isRecording ? "player-stop" : "player-record"
                active: root.isRecording
                onClicked: root.isRecording ? CameraModel.stopRecording(root.cameraId)
                                            : CameraModel.startRecording(root.cameraId)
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
        height: 20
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

    /* ----- Double-click → full-screen ----- */
    TapHandler {
        onDoubleTapped: root.openFullScreen(root.cameraId)
    }
}
