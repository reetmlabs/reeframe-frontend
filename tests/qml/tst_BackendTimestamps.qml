// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The backend sends its times as RFC 3339 strings. The models turn them into
// Unix seconds, which the views format.
TestCase {
    id: testCase
    name: "BackendTimestamps"
    when: windowShown

    function clearAllConnections() {
        const urls = CoordinatorManager.urls();
        for (let i = 0; i < urls.length; i++)
            CoordinatorManager.removeConnection(urls[i]);
    }

    function init() {
        clearAllConnections();
        const url = "http://127.0.0.1:1/coord-" + Date.now() + "-" + Math.random();
        CoordinatorManager.addConnection(url);
        const beId = "qmltest-be-" + Date.now() + "-" + Math.random();
        SiteManager.seedRemoteSiteForTest(url, beId, "Backend Timestamps", EmptyBackend.url);
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(beId);
        RunModel.clearTestRuns();
    }

    function cleanup() {
        EmptyBackend.clearRouteResponses();
        RunModel.clearTestRuns();
        SiteManager.clearRemoteSitesForTest();
        clearAllConnections();
        wait(50);
    }

    function test_rfc3339TimesBecomeUnixSeconds() {
        EmptyBackend.setRouteResponse("/pipelines/pt/runs?limit=50", JSON.stringify([{
            id: "rt1", pipeline_id: "pt", status: "completed", trigger_type: "manual",
            triggered_at: "2026-12-18T14:57:47.123456+00:00",
            completed_at: "2026-12-18T15:58:50+01:00",
            error: null
        }, {
            id: "rt2", pipeline_id: "pt", status: "running", trigger_type: "manual",
            triggered_at: "2026-12-18T14:57:47Z", completed_at: null, error: null
        }]));
        EmptyBackend.setRouteResponse("/pipelines/pt/runs/rt1", JSON.stringify({
            id: "rt1", status: "completed",
            nodes: [{ node_id: "n1", status: "completed", output: {}, error: null,
                      started_at: "2026-12-18T14:57:48.5Z",
                      completed_at: "2026-12-18T14:58:00.123456789Z" }]
        }));

        RunModel.refresh("pt");
        tryVerify(() => RunModel.runById("rt1").runId === "rt1", 3000);
        const t0 = Date.UTC(2026, 11, 18, 14, 57, 47) / 1000;
        compare(RunModel.runById("rt1").runTriggeredAt, t0);
        compare(RunModel.runById("rt1").runCompletedAt, t0 + 63);
        compare(RunModel.runById("rt2").runTriggeredAt, t0);
        compare(RunModel.runById("rt2").runCompletedAt, 0, "a running run has no end yet");

        RunModel.fetchRunDetail("pt", "rt1");
        tryVerify(() => RunModel.nodeResultsForRun("rt1").length === 1, 3000);
        const node = RunModel.nodeResultsForRun("rt1")[0];
        compare(node.startedAt, t0 + 1);
        compare(node.completedAt, t0 + 13);
    }

    function test_pipelineTimesBecomeUnixSeconds() {
        EmptyBackend.setRouteResponse("/pipelines", JSON.stringify([{
            id: "pt-created", name: "Dated", description: "", pipeline_type: "event",
            enabled: false, params: {}, validation_error_count: 0, validation_warning_count: 0,
            created_at: "2026-12-18T14:57:47.5+00:00", updated_at: "2026-12-18T15:57:47Z"
        }]));
        PipelineModel.refresh();
        tryVerify(() => PipelineModel.pipelineById("pt-created").pipelineId === "pt-created", 3000);
        const t0 = Date.UTC(2026, 11, 18, 14, 57, 47) / 1000;
        const pipeline = PipelineModel.pipelineById("pt-created");
        compare(pipeline.pipelineCreatedAt, t0);
        compare(pipeline.pipelineUpdatedAt, t0 + 3600);
    }
}
