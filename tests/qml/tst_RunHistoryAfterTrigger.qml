// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// Triggering the pipeline whose runs are on screen loads its runs again, so
// the new run appears even though no earlier run was still active.
TestCase {
    id: testCase
    name: "RunHistoryAfterTrigger"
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
        SiteManager.seedRemoteSiteForTest(url, beId, "Run History", EmptyBackend.url);
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(beId);
        RunModel.clearTestRuns();
    }

    function cleanup() {
        RunModel.stopPolling();
        EmptyBackend.clearRouteResponses();
        RunModel.clearTestRuns();
        SiteManager.clearRemoteSitesForTest();
        clearAllConnections();
        wait(50);
    }

    function run(id) {
        return { id: id, pipeline_id: "ph", status: "completed", trigger_type: "manual",
                 triggered_at: "2026-12-18T14:57:47Z", completed_at: "2026-12-18T14:57:50Z",
                 error: null };
    }

    function test_aTriggeredPipelineShowsItsNewRun() {
        EmptyBackend.setRouteResponse("/pipelines/ph/runs?limit=50", JSON.stringify([run("old")]));
        RunModel.startPolling("ph");
        tryCompare(RunModel, "count", 1, 3000);
        // Nothing is running, so polling has stopped by now.
        wait(2500);

        EmptyBackend.setRouteResponse("/pipelines/ph/runs?limit=50",
                                      JSON.stringify([run("new"), run("old")]));
        PipelineModel.triggerPipeline("ph", {});
        tryCompare(RunModel, "count", 2, 5000);
    }
}
