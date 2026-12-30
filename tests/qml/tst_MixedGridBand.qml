// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// The mixed grid's label and inline refusal follow MultiSite: two direct
// sites that don't report Pro run under the label, a third is refused.
TestCase {
    id: testCase
    name: "MixedGridBand"
    width: 900
    height: 400
    visible: true
    when: windowShown

    MixedGridBand { id: band; width: parent.width }

    property var _ids: []

    function cleanup() {
        MultiSite.gridSiteIds = [];
        MultiSite.dismissNotice();
        for (const id of testCase._ids)
            SiteManager.removeSite(id);
        testCase._ids = [];
    }

    function test_labelAndRefusal() {
        const label = findChild(band, "mixedGridLabel");
        const notice = findChild(band, "mixedGridNotice");
        compare(label.visible, false);
        testCase._ids = [SiteManager.addSite("Band A"), SiteManager.addSite("Band B"),
                         SiteManager.addSite("Band C")];
        verify(MultiSite.addToGrid(testCase._ids[0]));
        compare(label.visible, false);
        verify(MultiSite.addToGrid(testCase._ids[1]));
        tryCompare(label, "visible", true);
        compare(label.Accessible.name, "Pro Feature, for testing only");
        // No close button and no link on the label: the limit is the app's
        // own, with no server link to open.
        compare(findChild(band, "mixedGridLearnMore"), null);

        verify(!MultiSite.addToGrid(testCase._ids[2]));
        tryCompare(notice, "visible", true);
        verify(notice.text.indexOf("Reeframe Pro") >= 0);
        waitForRendering(band);
        const close = findChild(notice, "proNoticeClose");
        verify(close.visible && close.width > 0);
        mouseClick(close);
        tryCompare(notice, "visible", false);
    }
}
