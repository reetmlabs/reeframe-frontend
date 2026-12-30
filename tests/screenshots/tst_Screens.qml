// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// Renders the key screens with fixed data in the dark and light themes and
// compares each with its baseline in tests/screenshots/baselines.
TestCase {
    id: testCase
    name: "Screens"
    width: 1280
    height: 800
    visible: true
    when: windowShown

    readonly property string pipelineId: "pl-clips"
    readonly property var themes: ["dark", "light"]

    // The app's window paints Theme.surface behind every view.
    Rectangle {
        id: stage
        width: testCase.width
        height: testCase.height
        color: Theme.surface
    }

    function json(value) { return JSON.stringify(value) }

    function serveScenario() {
        EmptyBackend.setRouteResponse("/cameras", json([
            camera("cam-front", "Front Door", "Entrance", true),
            camera("cam-yard", "Back Yard", "Garden", false)
        ]));
        EmptyBackend.setRouteResponse("/sources", json([
            { id: "src-motion", name: "Front Door Motion", source_type: "mqtt",
              config: { broker_url: "mqtt://broker.local:1883", topic: "cameras/front/motion" },
              enabled: true },
            { id: "src-ha", name: "Home Assistant", source_type: "home_assistant",
              config: { url: "http://ha.local:8123" }, enabled: false }
        ]));
        EmptyBackend.setRouteResponse("/pipelines", json([
            { id: pipelineId, name: "Motion Clips", description: "Transcode motion clips to the archive",
              pipeline_type: "event", enabled: true, params: {},
              validation_error_count: 0, validation_warning_count: 0,
              created_at: "2026-12-01T09:00:00Z", updated_at: "2026-12-17T16:30:00Z" },
            { id: "pl-nightly", name: "Nightly Export", description: "Merge the day's clips",
              pipeline_type: "scheduled", enabled: false, params: {},
              validation_error_count: 1, validation_warning_count: 0,
              created_at: "2026-11-20T08:00:00Z", updated_at: "2026-12-10T08:00:00Z" }
        ]));
        EmptyBackend.setRouteResponse("/pipelines/" + pipelineId + "/runs?limit=50", json([
            run("run-failed", "failed", "2026-12-18T13:57:47Z", "2026-12-18T13:57:52Z",
                "configuration error: node node-transcode failed: transcode: media error: this clip is AV1"),
            run("run-ok", "completed", "2026-12-18T12:57:47Z", "2026-12-18T12:57:59Z", null)
        ]));
        EmptyBackend.setRouteResponse("/pipelines/" + pipelineId + "/runs/run-failed", json({
            id: "run-failed", status: "failed",
            error: "configuration error: node node-transcode failed: transcode: media error: this clip is AV1",
            nodes: [
                { node_id: "node-trigger", status: "completed", output: {}, error: null,
                  started_at: "2026-12-18T13:57:47Z", completed_at: "2026-12-18T13:57:47Z" },
                { node_id: "node-transcode", status: "failed", output: {},
                  error: "transcode: media error: this clip is AV1",
                  started_at: "2026-12-18T13:57:47Z", completed_at: "2026-12-18T13:57:52Z" }
            ]
        }));
        EmptyBackend.setRouteResponse("/pipelines/" + pipelineId + "/nodes", json([
            { id: "node-trigger", node_type: "trigger_root", label: "Motion", pos_x: 80, pos_y: 120 },
            { id: "node-transcode", node_type: "action", label: "Transcode", pos_x: 340, pos_y: 120,
              action_config: { action_type: "transcode", codec: "h264", bitrate_kbps: 2000,
                               preset: "medium", output_format: "mp4" } }
        ]));
        EmptyBackend.setRouteResponse("/pipelines/" + pipelineId + "/edges", json([
            { id: "edge-1", from_node_id: "node-trigger", to_node_id: "node-transcode", edge_type: "default" }
        ]));
        EmptyBackend.setRouteResponse("/pipelines/" + pipelineId + "/triggers", json([
            { id: "trig-1", config: { trigger_type: "event", source_id: "src-motion" } }
        ]));
        EmptyBackend.setRouteResponse("/cameras/cam-front/recordings/daily-summary*", json([
            { date: "2026-12-17", coverage_seconds: 5400, session_ranges: [
                { start: "2026-12-17T08:00:00Z", end: "2026-12-17T09:30:00Z",
                  size_bytes: 524288000, chunk_count: 9 } ] },
            { date: "2026-12-18", coverage_seconds: 1200, session_ranges: [
                { start: "2026-12-18T10:00:00Z", end: "2026-12-18T10:20:00Z",
                  size_bytes: 104857600, chunk_count: 2 } ] }
        ]));
        EmptyBackend.setRouteResponse("/cameras/cam-front/recordings?*", json([]));
        EmptyBackend.setRouteResponse("/cameras/cam-front/events*", json([]));
        EmptyBackend.setRouteResponse("/system/settings", json([
            { key: "recordings.retention_days", value: 14 }
        ]));
    }

    function camera(id, name, location, recording) {
        return { id: id, name: name, location: location, enabled: true, recording: recording,
                 rtsp_url: "rtsp://10.0.0.21:554/main", sub_rtsp_url: "", username: "",
                 main_restream_url: "", sub_restream_url: "", created_at: "2026-12-01T09:00:00Z" };
    }

    function run(id, status, triggeredAt, completedAt, error) {
        return { id: id, pipeline_id: pipelineId, status: status, trigger_type: "event",
                 triggered_at: triggeredAt, completed_at: completedAt, error: error };
    }

    function initTestCase() {
        serveScenario();
        const coordinator = "http://127.0.0.1:1/screenshots";
        CoordinatorManager.addConnection(coordinator);
        SiteManager.seedRemoteSiteForTest(coordinator, "be-screens", "HQ", EmptyBackend.url);
        SiteManager.activeSiteIndex = SiteManager.siteIndexById("be-screens");
        // Static overlay text, since the default slots show the current time.
        for (const slot of ["slotTl", "slotTc", "slotTr", "slotBl", "slotBc", "slotBr"])
            OverlayPrefs[slot] = "";
        OverlayPrefs.slotBl = "location";

        CameraModel.refresh();
        tryCompare(CameraModel, "count", 2, 5000);
        PipelineModel.refresh();
        tryVerify(() => PipelineModel.pipelineById(pipelineId).pipelineId === pipelineId, 5000);
        SourceModel.refresh();
        tryVerify(() => SourceModel.count === 2, 5000);
    }

    function init() {
        Theme.applyPreset("dark");
    }

    // Lets bindings, layout and the short theme animations settle. The grab
    // itself renders a fresh frame.
    function settle() {
        wait(500);
    }

    function compareInThemes(item, name, masks) {
        for (const theme of themes) {
            Theme.applyPreset(theme);
            settle();
            verify(Screenshots.matches(item, name + "-" + theme, masks || []), Screenshots.lastMessage);
        }
    }

    function show(component, properties) {
        const item = createTemporaryObject(component, stage, properties || {});
        verify(item !== null, "screen not created");
        return item;
    }

    Component { id: loginView; LoginView { anchors.fill: parent } }
    Component { id: matrixView; MatrixView { anchors.fill: parent } }
    Component { id: cameraPanel; CameraPanel { width: 300; height: stage.height } }
    Component { id: recordingsPanel; RecordingsPanel { width: 300; height: stage.height } }
    Component { id: pipelineList; PipelineListView { anchors.fill: parent } }
    Component { id: pipelineEditor; PipelineEditorView { anchors.fill: parent } }
    Component { id: runDetail; RunDetailView { anchors.fill: parent } }
    Component { id: settingsWindow; SettingsWindow { } }
    Component { id: sourceList; SourceListView { anchors.fill: parent } }
    Component { id: addCameraDialog; AddCameraDialog { } }
    // As wide as the timeline in the mockup of the Live area.
    Component { id: timelineBar; TimelineBar { width: 972 } }

    function test_01_login() {
        const view = show(loginView, { siteName: "HQ" });
        compareInThemes(view, "login");
    }

    function test_02_matrix() {
        TileLayoutModel.activeSiteId = "be-screens";
        const front = TileLayoutModel.addTile();
        TileLayoutModel.assignCamera(front, "cam-front");
        const yard = TileLayoutModel.addTile();
        TileLayoutModel.assignCamera(yard, "cam-yard");
        const view = show(matrixView);
        compareInThemes(view, "matrix");
        TileLayoutModel.removeTile(front);
        TileLayoutModel.removeTile(yard);
    }

    function test_03_cameraPanel() {
        const panel = show(cameraPanel);
        compareInThemes(panel, "camera-panel");
    }

    function test_04_addCameraDialog() {
        const dialog = show(addCameraDialog);
        dialog.open();
        tryCompare(dialog, "opened", true, 2000);
        compareInThemes(stage, "add-camera-dialog");
        dialog.close();
    }

    function test_05_recordingsPanel() {
        const panel = show(recordingsPanel);
        panel.showCamera("cam-front", "Front Door");
        tryVerify(() => findChild(panel, "recordingsPanelDayRow_1") !== null, 5000);
        // The range label names today's dates.
        compareInThemes(panel, "recordings-panel", [findChild(panel, "recordingsPanelRangeLabel")]);
    }

    function test_06_pipelineList() {
        const view = show(pipelineList);
        view.expandedId = pipelineId;
        tryCompare(RunModel, "count", 2, 5000);
        compareInThemes(view, "pipeline-list");
        view.expandedId = "";
    }

    function test_07_pipelineEditor() {
        const view = show(pipelineEditor, { pipelineId: pipelineId, pipelineName: "Motion Clips",
                                            pipelineEnabled: true });
        tryVerify(() => PipelineGraphModel.nodes.length === 2, 5000);
        compareInThemes(view, "pipeline-editor");
    }

    function test_08_runDetail() {
        RunModel.refresh(pipelineId);
        tryVerify(() => RunModel.runById("run-failed").runId === "run-failed", 5000);
        const failed = RunModel.runById("run-failed");
        const view = show(runDetail, {
            pipelineId: pipelineId, runId: "run-failed", runStatus: failed.runStatus,
            runTriggeredAt: failed.runTriggeredAt, runCompletedAt: failed.runCompletedAt,
            runError: failed.runError
        });
        tryVerify(() => view.liveNodeResults.length === 2, 5000);
        compareInThemes(view, "run-detail");
    }

    function test_09_settings() {
        const window = show(settingsWindow);
        Preferences.current = "appearance";
        Preferences.open = true;
        tryCompare(window, "opened", true, 2000);
        // The find field has focus, and its cursor blinks.
        compareInThemes(stage, "settings", [findChild(window.contentItem, "settingsFind")]);
        Preferences.open = false;
    }

    function test_10_sources() {
        const view = show(sourceList);
        compareInThemes(view, "sources");
    }

    function test_11_timeline() {
        const interval = (start, end, open) => ({ start: start, end: end, open: open });
        const event = (id, type, at) => ({ id: id, camera_id: "cam-front", event_type: type,
                                           occurred_at: at, payload: {} });
        EmptyBackend.setRouteResponse("/recordings/coverage?*", json({
            from: "2026-12-18T09:00:00Z", to: "2026-12-18T18:00:00Z",
            cameras: [{ camera_id: "cam-front", recording: true, intervals: [
                interval("2026-12-18T11:00:00Z", "2026-12-18T12:50:00Z", false),
                interval("2026-12-18T12:56:00Z", "2026-12-18T14:32:07Z", true)
            ] }]
        }));
        EmptyBackend.setRouteResponse("/events?*", json({ next_cursor: null, events: [
            event("e1", "scene_change", "2026-12-18T11:50:00Z"),
            event("e2", "motion_started", "2026-12-18T12:06:00Z"),
            event("e3", "motion_started", "2026-12-18T12:15:00Z"),
            event("e4", "motion_stopped", "2026-12-18T12:15:20Z"),
            event("e5", "tamper_detected", "2026-12-18T12:58:00Z"),
            event("e6", "motion_started", "2026-12-18T13:20:00Z"),
            event("e7", "scene_change", "2026-12-18T13:48:00Z"),
            event("e8", "motion_started", "2026-12-18T14:10:00Z"),
            event("e9", "signal_lost", "2026-12-18T14:21:00Z")
        ] }));
        Shell.timelineVisible = true;
        Timeline.setClockForTest("2026-12-18T14:32:07Z");
        Timeline.selectedCameraIds = ["cam-front"];
        TimelineController.seekTo("2026-12-18T13:24:10Z", "cam-front");
        const bar = show(timelineBar);
        tryVerify(() => Timeline.markers.length === 8 && Timeline.coverage.length === 2, 5000);
        compareInThemes(bar, "timeline");
        TimelineController.goLive();
        Timeline.selectedCameraIds = [];
        EmptyBackend.setRouteResponse("/recordings/coverage?*", json({ cameras: [] }));
        EmptyBackend.setRouteResponse("/events?*", json({ events: [], next_cursor: null }));
    }
}
