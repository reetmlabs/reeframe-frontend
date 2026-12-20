// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ThemeManager.h"

#include <QSignalSpy>
#include <QTest>

class TestThemeManager : public QObject {
    Q_OBJECT

  private slots:
    void startsDark() {
        ThemeManager theme(nullptr);
        QVERIFY(theme.isDark());
        QCOMPARE(theme.bgPanel(), QColor("#18191D"));
        QCOMPARE(theme.currentPreset(), QStringLiteral("dark"));
    }

    void presetsSwapEveryColor() {
        ThemeManager theme(nullptr);
        QSignalSpy spy(&theme, &ThemeManager::themeChanged);
        theme.applyPreset(QStringLiteral("light"));
        QCOMPARE(spy.count(), 1);
        QVERIFY(!theme.isDark());
        QCOMPARE(theme.textPrimary(), QColor("#17181B"));
        theme.applyPreset(QStringLiteral("high-contrast"));
        QCOMPARE(theme.focus(), QColor("#FFE14D"));
        QCOMPARE(theme.textOnAccent(), QColor("#000000"));
    }

    void unknownPresetChangesNothing() {
        ThemeManager theme(nullptr);
        QSignalSpy spy(&theme, &ThemeManager::themeChanged);
        theme.applyPreset(QStringLiteral("sepia"));
        QCOMPARE(spy.count(), 0);
        QCOMPARE(theme.currentPreset(), QStringLiteral("dark"));
    }

    void videoIsAlwaysBlack() {
        for (auto p : {ThemeManager::darkPalette(), ThemeManager::lightPalette(),
                       ThemeManager::highContrastPalette()})
            QCOMPARE(p.bgVideo, QColor("#000000"));
    }

    void wideScreensGetLargerSizes() {
        QCOMPARE(ThemeManager::scaleForScreen(QSize(1920, 1080)), 1.0);
        QCOMPARE(ThemeManager::scaleForScreen(QSize(1536, 864)), 1.0);
        QCOMPARE(ThemeManager::scaleForScreen(QSize(2560, 1440)), 1.125);
        QCOMPARE(ThemeManager::scaleForScreen(QSize(3840, 2160)), 1.25);
    }

    void sizesFollowScreenAndInterfaceSize() {
        ThemeManager theme(nullptr);
        QCOMPARE(theme.fontM(), 13);
        QCOMPARE(theme.rowHeight(), 32);
        QSignalSpy spy(&theme, &ThemeManager::scaleChanged);
        theme.setScreenSize(QSize(3840, 2160));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(theme.rowHeight(), 40);
        theme.setScreenSize(QSize(3840, 2160));
        QCOMPARE(spy.count(), 1);
        theme.setInterfaceSize(0);
        QCOMPARE(theme.rowHeight(), 36);
        theme.setInterfaceSize(9);
        QCOMPARE(theme.interfaceSize(), 2);
    }
};

QTEST_GUILESS_MAIN(TestThemeManager)
#include "tst_ThemeManager.moc"
