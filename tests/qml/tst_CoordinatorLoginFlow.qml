// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// Coverage for signing in right after adding a Coordinator connection: the
// row's client binding must be live immediately, not frozen null. No real
// Coordinator server exists in this harness, so success is simulated via
// restoreSession() (same convention as tst_LoginView.qml).
TestCase {
    id: testCase
    name: "CoordinatorLoginFlow"
    width: 1280
    height: 800
    visible: true
    when: windowShown

    CoordinatorManagerView { id: view; anchors.fill: parent }

    function clearAllConnections() {
        const urls = CoordinatorManager.urls();
        for (let i = 0; i < urls.length; i++)
            CoordinatorManager.removeConnection(urls[i]);
    }

    function initTestCase() { clearAllConnections(); }
    function cleanup() { clearAllConnections(); }

    function test_signInRightAfterAddingAConnectionUpdatesLiveWithoutReopeningThePage() {
        const url = "https://coord-" + Date.now() + "-" + Math.random() + ".test";
        CoordinatorManager.addConnection(url);
        wait(50);

        const row = findChild(view, "coordinatorRow_" + url);
        verify(row !== null, "endpoint row not found right after addConnection");
        compare(row.active, true);
        // The page's client must already be a real CoordinatorClient.
        verify(view.client !== null, "the page's client was null right after addConnection");

        const signInBtn = findChild(view, "coordinatorSignInButton");
        verify(signInBtn !== null && signInBtn.visible, "sign-in button not found");
        mouseClick(signInBtn);

        const loginDialog = findChild(view, "coordinatorLoginDialog");
        verify(loginDialog !== null, "login dialog not found");
        tryCompare(loginDialog, "opened", true);
        verify(loginDialog.client !== null,
               "loginDialog.client was null, so signIn() would have been a silent no-op");

        loginDialog.client.restoreSession("bob", "faketoken", "fakerefresh");

        const sessionLabel = findChild(view, "coordinatorSessionLabel");
        tryCompare(sessionLabel, "text", qsTr("Signed in as %1").arg("bob"));
        tryCompare(signInBtn, "text", qsTr("Sign out"));
        tryCompare(loginDialog, "opened", false);
    }

    function test_theDeploymentOffersEndpointsAndTheModeSwitches() {
        const url = "https://coord-" + Date.now() + ".test";
        CoordinatorManager.addConnection(url);
        wait(50);
        compare(findChild(view, "coordinatorEmptyState").visible, false);
        compare(findChild(view, "addCoordinatorDialog").visible, false);

        mouseClick(findChild(view, "addEndpointButton"));
        const endpointDialog = findChild(view, "addEndpointDialog");
        tryCompare(endpointDialog, "opened", true);
        Connection.closeEndpointDialog();
        tryCompare(endpointDialog, "visible", false);

        mouseClick(findChild(view, "changeCoordinatorButton"));
        tryCompare(Connection, "confirmOpen", true);
        compare(Connection.confirmTitle, qsTr("Change Coordinator?"));
        Connection.cancelSwitch();
        mouseClick(findChild(view, "useDirectSitesButton"));
        tryCompare(Connection, "confirmOpen", true);
        compare(Connection.confirmTitle, qsTr("Switch to direct sites?"));
        Connection.cancelSwitch();
    }

    function test_withNoModeAddCoordinatorOpensTheDialog() {
        const empty = findChild(view, "coordinatorEmptyState");
        tryCompare(empty, "visible", true);
        mouseClick(findChild(empty, "emptyStateActionButton"));
        const dialog = findChild(view, "addCoordinatorDialog");
        tryCompare(dialog, "opened", true);
        Connection.clearPendingAdd();
        tryCompare(dialog, "visible", false);
    }
}
