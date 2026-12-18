// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// A backend's restream login is fetched once a session exists and is added
// only to the URL the player opens. A backend that answers 404 needs no
// login, so its restream URLs stay as they are.
TestCase {
    id: testCase
    name: "RestreamCredentials"
    when: windowShown

    property var client: null

    function init() {
        EmptyBackend.restreamPassword = "";
        testCase.client = TestFactory.newBackendClient(EmptyBackend.url);
    }

    function cleanup() {
        testCase.client.destroy();
        testCase.client = null;
        EmptyBackend.restreamPassword = "";
    }

    function signInAndSettle() {
        const before = EmptyBackend.requestCountFor("/restream/credentials");
        testCase.client.restoreSession("alice", "token", "refresh");
        tryVerify(() => EmptyBackend.requestCountFor("/restream/credentials") > before, 2000);
        wait(100);
    }

    function test_theLoginIsAddedToRestreamUrlsOfThatBackend() {
        EmptyBackend.restreamPassword = "s3cret";
        signInAndSettle();
        tryCompare(testCase.client, "hasRestreamCredentials", true, 2000);

        TestFactory.bindRestreamUrl("rtsp://10.0.0.5:8554/cam_1/sub", testCase.client);
        compare(TestFactory.authenticatedRestreamUrl("rtsp://10.0.0.5:8554/cam_2/main"),
                "rtsp://restream:s3cret@10.0.0.5:8554/cam_2/main");
        compare(TestFactory.authenticatedRestreamUrl("rtsp://10.0.0.6:8554/cam_1/sub"),
                "rtsp://10.0.0.6:8554/cam_1/sub", "another server gets no login");
    }

    function test_aBackendAnswering404NeedsNoLogin() {
        signInAndSettle();
        compare(testCase.client.hasRestreamCredentials, false);

        TestFactory.bindRestreamUrl("rtsp://10.0.1.5:8554/cam_1/sub", testCase.client);
        compare(TestFactory.authenticatedRestreamUrl("rtsp://10.0.1.5:8554/cam_1/sub"),
                "rtsp://10.0.1.5:8554/cam_1/sub");
    }

    function test_signingOutForgetsTheLogin() {
        EmptyBackend.restreamPassword = "s3cret";
        signInAndSettle();
        tryCompare(testCase.client, "hasRestreamCredentials", true, 2000);

        testCase.client.logout();
        tryCompare(testCase.client, "hasRestreamCredentials", false, 2000);
        TestFactory.bindRestreamUrl("rtsp://10.0.2.5:8554/cam_1/sub", testCase.client);
        compare(TestFactory.authenticatedRestreamUrl("rtsp://10.0.2.5:8554/cam_1/sub"),
                "rtsp://10.0.2.5:8554/cam_1/sub");
    }

    function test_urlsWithTheirOwnLoginOrOtherSchemesAreLeftAlone() {
        EmptyBackend.restreamPassword = "s3cret";
        signInAndSettle();
        tryCompare(testCase.client, "hasRestreamCredentials", true, 2000);

        TestFactory.bindRestreamUrl("rtsp://10.0.3.5:8554/cam_1/sub", testCase.client);
        compare(TestFactory.authenticatedRestreamUrl("rtsp://me:pw@10.0.3.5:8554/cam_1/sub"),
                "rtsp://me:pw@10.0.3.5:8554/cam_1/sub");
        TestFactory.bindRestreamUrl("http://10.0.3.5:8554/x", testCase.client);
        compare(TestFactory.authenticatedRestreamUrl("http://10.0.3.5:8554/x"),
                "http://10.0.3.5:8554/x");
    }
}
