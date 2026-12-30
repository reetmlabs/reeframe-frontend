// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The brand logo: the top bar's symbol and the sign-in and first run logos load, follow the
// theme, and the small cut is used below 32 px.
TestCase {
    id: testCase
    name: "BrandLogo"
    width: 1200
    height: 800
    visible: true
    when: windowShown

    App { id: app; anchors.fill: parent }
    LoginView { id: login; width: 600; height: 500; visible: false }
    BrandLogo { id: small; height: 24 }

    function cleanup() { Theme.applyPreset("dark") }

    function test_topBarShowsTheSymbolForTheTheme() {
        const logo = findChild(app, "brandLogo")
        verify(logo)
        tryCompare(logo, "status", Image.Ready)
        compare(String(logo.source), "qrc:/brand/logo/reeframe-symbol-small-color-on-dark.svg")
        Theme.applyPreset("light")
        compare(String(logo.source), "qrc:/brand/logo/reeframe-symbol-small-color-on-light.svg")
        tryCompare(logo, "status", Image.Ready)
    }

    function test_signInShowsTheHorizontalLogo() {
        const logo = findChild(login, "loginLogo")
        tryCompare(logo, "status", Image.Ready)
        verify(logo.height >= 32)
        compare(String(logo.source), "qrc:/brand/logo/reeframe-horizontal-color-on-dark.svg")
        verify(Math.abs(logo.width / logo.height - 1086.33 / 177) < 0.05)
    }

    function test_firstRunShowsTheHorizontalLogo() {
        const logo = findChild(app, "firstRunLogo")
        verify(logo)
        tryCompare(logo, "status", Image.Ready)
        compare(String(logo.source), "qrc:/brand/logo/reeframe-horizontal-color-on-dark.svg")
    }

    function test_smallHeightsUseTheSmallCut() {
        compare(String(small.source), "qrc:/brand/logo/reeframe-horizontal-small-color-on-dark.svg")
        tryCompare(small, "status", Image.Ready)
    }
}
