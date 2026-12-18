// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The run list carries no node results, so Run Detail loads them from the
// run's own endpoint. A failed node then shows the backend's message, such as
// an AV1 input that transcode can't decode.
TestCase {
    id: testCase
    name: "RunNodeErrors"
    width: 400
    height: 600
    visible: true
    when: windowShown

    readonly property string nodeError:
        "transcode: media error: only H.264 and H.265 inputs can be decoded, this clip is AV1"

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
        SiteManager.seedRemoteSiteForTest(url, beId, "Run Node Errors", EmptyBackend.url);
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(beId);
        verify(SiteManager.clientForSite(beId) !== null, "site client not found");
        RunModel.clearTestRuns();
    }

    function cleanup() {
        EmptyBackend.clearRouteResponses();
        RunModel.clearTestRuns();
        SiteManager.clearRemoteSitesForTest();
        clearAllConnections();
        wait(50);
    }

    function test_runDetailLoadsTheFailedNodesMessage() {
        const runId = "qmltest-run-" + Date.now();
        EmptyBackend.setRouteResponse("/pipelines/p1/runs/" + runId, JSON.stringify({
            id: runId, status: "failed", error: "configuration error: node n1 failed: " + nodeError,
            nodes: [{ node_id: "n1", status: "failed", output: {}, error: nodeError }]
        }));
        RunModel.insertTestRun(runId, "failed", "configuration error: node n1 failed: " + nodeError, []);

        const view = createTemporaryObject(runDetail, testCase, { pipelineId: "p1", runId: runId });
        verify(view !== null);
        tryVerify(() => view.liveNodeResults.length === 1, 3000);
        compare(view.liveNodeResults[0].status, "failed");
        compare(view.liveNodeResults[0].error, nodeError);
    }

    Component {
        id: runDetail
        RunDetailView { width: 400; height: 600 }
    }
}
