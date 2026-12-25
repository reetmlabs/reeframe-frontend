// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// Coverage for SiteManager.importDefaultSites(): the first site listed in the
// installer's defaults file is added on a fresh install, while an invalid
// file, existing sites, Coordinator mode and an earlier import all leave the
// site list alone. Each test uses its own SiteManager on the shared database,
// so the app-wide one and the models that follow it are never touched.
TestCase {
    id: testCase
    name: "DefaultSitesImport"
    when: windowShown

    property var sites: null

    Instantiator {
        id: rows
        model: testCase.sites
        delegate: QtObject {
            required property string siteName
            required property string sitePrimaryUrl
        }
    }

    function clearAllConnections() {
        const urls = CoordinatorManager.urls();
        for (let i = 0; i < urls.length; i++)
            CoordinatorManager.removeConnection(urls[i]);
    }

    function removeAllLocalSites(sites) {
        while (sites.count > 0) {
            sites.activeSiteIndex = 0;
            sites.removeSite(sites.activeSiteId);
        }
    }

    function init() {
        clearAllConnections();
        tryCompare(CoordinatorManager, "isCoordinatorMode", false);
        testCase.sites = TestFactory.newSiteManager();
        compare(testCase.sites.count, 0, "test database should hold no local sites");
        testCase.sites.resetDefaultSitesImportForTest();
    }

    // Sites are removed before the connections, so the shared SiteManager
    // finds none of them when it reloads local sites on leaving Coordinator mode.
    function cleanup() {
        const sites = testCase.sites;
        testCase.sites = null;
        removeAllLocalSites(sites);
        sites.resetDefaultSitesImportForTest();
        sites.destroy();
        clearAllConnections();
        wait(50);
    }

    function writeDefaults(content) {
        return TestFiles.write("frontend-defaults.json", content);
    }

    function test_addsTheListedSitesWithTheirUrls() {
        const path = writeDefaults(JSON.stringify({
            sites: [{ name: "This computer", url: EmptyBackend.url }]
        }));

        compare(testCase.sites.importDefaultSites(path), 1);
        compare(testCase.sites.count, 1);
        compare(rows.count, 1);
        compare(rows.objectAt(0).siteName, "This computer");
        compare(rows.objectAt(0).sitePrimaryUrl, EmptyBackend.url);
        compare(testCase.sites.activeSiteName, "This computer");
    }

    function test_importsEverySiteInDirectMode() {
        const path = writeDefaults(JSON.stringify({
            sites: [{ name: "First", url: EmptyBackend.url },
                    { name: "Second", url: EmptyBackend.url.replace("http:", "https:") },
                    { name: "Third", url: "http://127.0.0.1:1" }]
        }));

        compare(testCase.sites.importDefaultSites(path), 3);
        compare(testCase.sites.count, 3);
        compare(rows.count, 3);
        compare(rows.objectAt(0).siteName, "First");
        compare(rows.objectAt(0).sitePrimaryUrl, EmptyBackend.url);
        compare(rows.objectAt(2).siteName, "Third");
        compare(testCase.sites.activeSiteName, "First");
    }

    function test_emptySiteListAddsNothing() {
        compare(testCase.sites.importDefaultSites(writeDefaults("{\"sites\": []}")), 0);
        compare(testCase.sites.count, 0);
    }

    function test_missingFileAddsNothing() {
        compare(testCase.sites.importDefaultSites(TestFiles.path("does-not-exist.json")), 0);
        compare(testCase.sites.count, 0);
    }

    function test_invalidFilesAreIgnored_data() {
        return [
            { tag: "not json", content: "{ sites: " },
            { tag: "not an object", content: "[]" },
            { tag: "no sites array", content: "{\"sites\": {}}" },
            { tag: "entry not an object", content: "{\"sites\": [\"x\"]}" },
            { tag: "missing name", content: "{\"sites\": [{\"url\": \"http://localhost:8080\"}]}" },
            { tag: "missing url", content: "{\"sites\": [{\"name\": \"A\"}]}" },
            { tag: "url without scheme", content: "{\"sites\": [{\"name\": \"A\", \"url\": \"localhost:8080\"}]}" },
            { tag: "one bad entry", content: "{\"sites\": [{\"name\": \"A\", \"url\": \"http://localhost:8080\"}, {\"name\": \"\", \"url\": \"http://x.test\"}]}" },
        ];
    }

    function test_invalidFilesAreIgnored(data) {
        ignoreWarning(/SiteManager: ignoring default sites file/);
        compare(testCase.sites.importDefaultSites(writeDefaults(data.content)), 0);
        compare(testCase.sites.count, 0);
    }

    function test_existingSitesAreLeftAlone() {
        testCase.sites.addSite("Already here");
        const path = writeDefaults(JSON.stringify({
            sites: [{ name: "This computer", url: "http://localhost:8080" }]
        }));

        compare(testCase.sites.importDefaultSites(path), 0);
        compare(rows.count, 1);
        compare(rows.objectAt(0).siteName, "Already here");
    }

    function test_runsOnlyOnce() {
        const path = writeDefaults(JSON.stringify({
            sites: [{ name: "This computer", url: EmptyBackend.url }]
        }));
        compare(testCase.sites.importDefaultSites(path), 1);
        removeAllLocalSites(testCase.sites);

        compare(testCase.sites.importDefaultSites(path), 0);
        compare(testCase.sites.count, 0);
    }

    function test_skippedInCoordinatorMode() {
        CoordinatorManager.addConnection("https://coord-" + Date.now() + ".test");
        tryCompare(CoordinatorManager, "isCoordinatorMode", true);
        const path = writeDefaults(JSON.stringify({
            sites: [{ name: "This computer", url: "http://localhost:8080" }]
        }));

        compare(testCase.sites.importDefaultSites(path), 0);
        compare(testCase.sites.count, 0);
    }
}
