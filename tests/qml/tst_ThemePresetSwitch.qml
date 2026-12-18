// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtTest
import Reeframe

// Switching presets at runtime updates every binding to a theme color, not
// only the ones that read isDark.
TestCase {
    id: testCase
    name: "ThemePresetSwitch"

    Rectangle {
        id: swatch
        color: Theme.surfaceCard
        border.color: Theme.border
        Text { id: label; color: Theme.textPrimary }
    }

    function cleanup() {
        Theme.applyPreset("dark");
    }

    function test_aPresetUpdatesBoundColors() {
        Theme.applyPreset("light");
        compare(swatch.color, Theme.surfaceCard);
        compare(swatch.border.color, Theme.border);
        compare(label.color, Theme.textPrimary);
        verify(!Theme.isDark);

        Theme.applyPreset("dark");
        compare(label.color, Theme.textPrimary);
        verify(Theme.isDark);
    }
}
