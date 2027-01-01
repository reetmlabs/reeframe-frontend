// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// An HTTPS server is trusted by the certificate fingerprint the user
// compared and accepted. First run asks for it before signing in; a site's
// server that isn't trusted, or whose certificate changed, covers the app
// until it is dealt with.
TestCase {
    id: testCase
    name: "ServerTrust"
    width: 1300
    height: 860
    visible: true
    when: windowShown

    App { id: app; anchors.fill: parent }

    readonly property var client: SiteManager.activeSiteId.length > 0
        ? SiteManager.clientForSite(SiteManager.activeSiteId) : null

    // Clicks item once the window's layouts have placed it: a view that just
    // became visible may still be at its old position until its polish runs.
    function click(item) {
        verify(waitForPolish(testCase.Window.window))
        mouseClick(item)
    }

    function initTestCase() {
        compare(SiteManager.count, 0, "first run needs a computer without sites")
        EmptyBackend.tls = 1
        Shell.currentArea = "live"
        FirstRun.start()
    }

    function cleanupTestCase() {
        if (FirstRun.active)
            FirstRun.skip()
        for (let i = SiteManager.count - 1; i >= 0; --i)
            SiteManager.removeSite(SiteManager.activeSiteId)
        EmptyBackend.tls = 0
        Shell.currentArea = "live"
    }

    function test_1_firstRunShowsTheFingerprintBeforeSigningIn() {
        verify(FirstRun.active)
        // No scheme: https is meant.
        FirstRun.serverUrl = EmptyBackend.url.replace("https://", "")
        click(findChild(app, "firstRunContinue"))
        tryCompare(FirstRun, "testTone", "warning", 5000)
        compare(FirstRun.step, 0)
        compare(FirstRun.fingerprint, EmptyBackend.fingerprint)
        const block = findChild(app, "firstRunFingerprint")
        verify(block.visible)
        compare(findChild(block, "serverFingerprint").text, EmptyBackend.fingerprint)

        click(findChild(block, "trustServer"))
        // Continue goes on by itself once the server is trusted.
        tryCompare(FirstRun, "step", 1, 5000)
        tryCompare(testCase.client, "trust", "trusted", 5000)
        compare(testCase.client.pinnedFingerprint, EmptyBackend.fingerprint)
        verify(!findChild(app, "serverTrustView").visible)
        FirstRun.skip()
        verify(!FirstRun.active)
    }

    function test_2_aChangedCertificateIsRefused() {
        EmptyBackend.tls = 2
        testCase.client.checkHealth()
        tryCompare(testCase.client, "trust", "changed", 5000)
        const view = findChild(app, "serverTrustView")
        verify(view.visible)
        compare(findChild(view, "serverFingerprint").text, EmptyBackend.otherFingerprint)
        verify(!findChild(view, "trustServer").visible, "a changed certificate can't be trusted here")
        verify(!findChild(app, "loginView").visible, "no password goes to it")
        compare(testCase.client.pinnedFingerprint, EmptyBackend.fingerprint)

        // Sites stays reachable, to remove the server.
        click(findChild(view, "serverTrustSites"))
        compare(Shell.currentArea, "sites")
        verify(!view.visible)
        Shell.currentArea = "live"
        verify(view.visible)

        // The usual certificate is back: Try again connects.
        EmptyBackend.tls = 1
        click(findChild(view, "serverTrustRetry"))
        tryCompare(testCase.client, "trust", "trusted", 5000)
        verify(!view.visible)
    }

    function test_3_aSiteAddedUntestedIsTrustedFromTheCover() {
        const site = SiteManager.addSite("Second")
        SiteManager.addNode(site, EmptyBackend.url)
        SiteManager.requestActiveSite(SiteManager.siteIndexById(site))
        tryCompare(SiteManager, "activeSiteId", site, 5000)
        tryCompare(testCase.client, "trust", "unknown", 5000)
        const view = findChild(app, "serverTrustView")
        verify(view.visible)
        verify(!findChild(app, "loginView").visible)
        click(findChild(view, "trustServer"))
        tryCompare(testCase.client, "trust", "trusted", 5000)
        verify(!view.visible)
        // Then the usual sign-in.
        tryVerify(() => findChild(app, "loginView").visible, 5000)
    }
}
