// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// F1 opens the shortcut sheet from anywhere, Esc closes it, and while it is
// open the area shortcuts stay quiet.
TestCase {
    name: "ShortcutSheet"
    width: 1280
    height: 800
    visible: true
    when: windowShown

    App { id: app; anchors.fill: parent }

    function sheet() { return findChild(app, "shortcutSheet"); }

    function cleanup() { sheet().close(); }

    function test_f1OpensAndEscapeCloses() {
        const s = sheet();
        verify(s !== null);
        keyClick(Qt.Key_F1);
        tryCompare(s, "opened", true);
        verify(Shell.modalOpen);
        verify(s.sheet.length >= 4);
        compare(s.sheet[0].title, "Global");

        keyClick(Qt.Key_Escape);
        tryCompare(s, "opened", false);
        verify(!Shell.modalOpen);
    }

    function test_areaKeysWaitWhileOpen() {
        Shell.currentArea = "live";
        keyClick(Qt.Key_F1);
        tryCompare(sheet(), "opened", true);
        keyClick(Qt.Key_5, Qt.ControlModifier);
        compare(Shell.currentArea, "live");
    }
}
