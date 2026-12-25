// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The site badge outside the grid: the Settings choice of when tiles show
// it, and editing a site's code and colour from its row in Sites.
TestCase {
    id: testCase
    name: "SiteBadges"
    width: 1000
    height: 700
    visible: true
    when: windowShown

    property string siteId: ""

    SettingsView {
        id: settingsView
        width: 1000
        height: 700
    }

    Item {
        id: sitesPage
        width: 1000
        height: 700
        visible: false
        SiteManagerView { anchors.fill: parent }
        SiteBadgeDialog {}
    }

    function cleanup() {
        OverlayPrefs.siteBadge = "auto";
        SiteBadgeEdit.close();
        if (testCase.siteId.length > 0) {
            SiteFacts.setShortCode(testCase.siteId, "");
            SiteFacts.setColor(testCase.siteId, "");
            SiteManager.removeSite(testCase.siteId);
            testCase.siteId = "";
        }
        settingsView.visible = true;
        sitesPage.visible = false;
    }

    function test_theSettingOffersEveryChoiceAndApplies() {
        settingsView.currentTab = 0;
        const combo = findChild(settingsView, "siteBadgeCombo");
        verify(combo !== null, "site badge choice not found");
        compare(combo.count, 3);
        compare(combo.currentValue, "auto");
        combo.valueSelected("never");
        // Only the draft changes until Apply.
        compare(OverlayPrefs.siteBadge, "auto");
        mouseClick(findChild(settingsView, "settingsApplyButton"));
        compare(OverlayPrefs.siteBadge, "never");
        combo.valueSelected("always");
        mouseClick(findChild(settingsView, "settingsApplyButton"));
        compare(OverlayPrefs.siteBadge, "always");
    }

    function test_aSitesBadgeIsEditedFromItsRow() {
        settingsView.visible = false;
        sitesPage.visible = true;
        testCase.siteId = SiteManager.addSite("Badge Test Depot");
        tryVerify(() => findChild(sitesPage, "siteBadgeButton_" + testCase.siteId) !== null,
                  3000, "badge button not found");
        const button = findChild(sitesPage, "siteBadgeButton_" + testCase.siteId);
        tryCompare(button, "visible", true);
        verify(button.Accessible.name.indexOf("Badge Test Depot") !== -1);
        const before = SiteFacts.shortCode(testCase.siteId);
        verify(before.length >= 2);

        mouseClick(button);
        compare(SiteBadgeEdit.isOpen, true);
        compare(SiteBadgeEdit.code, before);
        const field = findChild(sitesPage, "siteBadgeCodeField");
        verify(field !== null, "code field not found");
        tryCompare(field, "activeFocus", true);
        keyClick(Qt.Key_A, Qt.ControlModifier);
        keyClick(Qt.Key_X);
        compare(SiteBadgeEdit.code, "X");
        tryCompare(findChild(sitesPage, "siteBadgeError"), "visible", true);
        compare(findChild(sitesPage, "siteBadgeSave").enabled, false);
        keyClick(Qt.Key_Y);
        keyClick(Qt.Key_Z);
        compare(SiteBadgeEdit.code, "XYZ");
        compare(findChild(sitesPage, "siteBadgeSave").enabled, true);
        mouseClick(findChild(sitesPage, "siteBadgeSave"));
        compare(SiteBadgeEdit.isOpen, false);
        compare(SiteFacts.shortCode(testCase.siteId), "XYZ");
        tryCompare(button.Accessible, "name", "Edit badge of Badge Test Depot, now XYZ");
    }
}
