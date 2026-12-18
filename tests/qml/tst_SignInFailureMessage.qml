// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// A rejected sign-in reports the backend's own error text, which the login
// screen shows. QRestReply::errorString() is empty for HTTP error statuses.
TestCase {
    id: testCase
    name: "SignInFailureMessage"
    when: windowShown

    property var client: null

    SignalSpy {
        id: failedSpy
        target: testCase.client
        signalName: "signInFailed"
    }

    function cleanup() {
        if (testCase.client)
            testCase.client.destroy();
        testCase.client = null;
        failedSpy.clear();
    }

    function test_theBackendsMessageIsReported() {
        testCase.client = TestFactory.newBackendClient(RejectingBackend.url);
        testCase.client.signIn("admin", "wrong");
        failedSpy.wait(3000);
        compare(failedSpy.signalArguments[0][0], "unauthorized");
    }

    function test_anUnreachableBackendReportsTheNetworkError() {
        testCase.client = TestFactory.newBackendClient("http://127.0.0.1:1");
        testCase.client.signIn("admin", "wrong");
        failedSpy.wait(3000);
        verify(failedSpy.signalArguments[0][0].length > 0, "message should not be empty");
    }
}
