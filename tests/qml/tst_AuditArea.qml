// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The Audit area against the fake backend's activity log: the table fills,
// and a Pro action on this Community server shows the server's message
// where it was clicked.
TestCase {
    id: testCase
    name: "AuditArea"
    width: 1400
    height: 900
    visible: true
    when: windowShown

    property string siteId: ""

    App { id: app; anchors.fill: parent }

    function initTestCase() {
        siteId = SiteManager.addSite("Audit Site " + Date.now());
        SiteManager.addNode(siteId, ScenarioBackend.url);
        SiteManager.activeSiteIndex = SiteManager.siteIndexById(siteId);
        const client = SiteManager.clientForSite(siteId);
        client.signIn("admin", "e2e-password");
        tryCompare(client, "permissionsKnown", true, 5000);
        Shell.currentArea = "audit";
    }

    function cleanupTestCase() {
        Shell.setSection("audit", "activity");
        Shell.currentArea = "live";
        SiteManager.removeSite(siteId);
    }

    function test_1_tableFillsFromTheServer() {
        const table = findChild(app, "auditTable");
        verify(table !== null);
        tryVerify(() => table.count >= 6, 5000);
        verify(Audit.canRead);
        mouseClick(table.itemAtIndex(1));
        tryCompare(Audit, "selectedRow", 1);
        verify(Audit.selectedDetails.length > 3);
    }

    function test_2_exportShowsTheProMessageAboveTheTable() {
        mouseClick(findChild(app, "auditExport"));
        const notice = findChild(app, "auditNotice");
        tryCompare(notice, "visible", true, 3000);
        compare(notice.text, "Exporting the activity log needs Reeframe Pro.");
        verify(notice.pro);
        mouseClick(findChild(notice, "proNoticeClose"));
        tryCompare(notice, "visible", false);
    }

    function test_3_retentionPastTheLimitIsRefusedByTheServer() {
        Shell.setSection("audit", "retention");
        const days = findChild(app, "auditRetentionDays");
        tryVerify(() => days !== null && days.value === 90, 3000);
        Audit.draftRetentionDays = 400;
        compare(days.value, 400);
        mouseClick(findChild(app, "auditRetentionSave"));
        const notice = findChild(app, "auditRetentionNotice");
        tryCompare(notice, "visible", true, 3000);
        verify(notice.text.indexOf("90 days") >= 0);
        compare(Audit.retentionDays, 90);
        tryCompare(days, "value", 90);
    }
}
