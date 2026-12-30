// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ThemeManager.h"

#include <QSignalSpy>
#include <QTest>

#include <cmath>

namespace {
// WCAG 2 contrast ratio of two opaque colors.
double luminance(const QColor& c) {
    auto channel = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}
double contrast(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
} // namespace

class TestThemeManager : public QObject {
    Q_OBJECT

  private slots:
    void startsDark() {
        ThemeManager theme(nullptr);
        QVERIFY(theme.isDark());
        QCOMPARE(theme.bgWork(), QColor("#15171A"));
        QCOMPARE(theme.accent(), QColor("#FF7F5C"));
        QCOMPARE(theme.currentPreset(), QStringLiteral("dark"));
    }

    void presetsSwapEveryColor() {
        ThemeManager theme(nullptr);
        QSignalSpy spy(&theme, &ThemeManager::themeChanged);
        theme.applyPreset(QStringLiteral("light"));
        QCOMPARE(spy.count(), 1);
        QVERIFY(!theme.isDark());
        QCOMPARE(theme.textPrimary(), QColor("#1B1E22"));
        QCOMPARE(theme.bgWork(), QColor("#F4F4F2"));
        theme.applyPreset(QStringLiteral("high-contrast"));
        QCOMPARE(theme.focus(), QColor("#FFE14D"));
        QCOMPARE(theme.textOnAccent(), QColor("#000000"));
    }

    void textAndFocusMeetWcagAaOnEverySurface() {
        for (const auto& p : {ThemeManager::darkPalette(), ThemeManager::lightPalette(),
                              ThemeManager::highContrastPalette()}) {
            for (const QColor& bg : {p.bgApp, p.bgPanel, p.bgWork, p.bgRaised, p.bgHover}) {
                for (const QColor& fg : {p.textPrimary, p.textSecondary, p.textTertiary, p.accent,
                                         p.danger, p.warning, p.ok})
                    QVERIFY2(contrast(fg, bg) >= 4.5,
                             qPrintable(fg.name() + " on " + bg.name()));
                QVERIFY2(contrast(p.focus, bg) >= 3.0, qPrintable(p.focus.name() + " on " + bg.name()));
            }
            QVERIFY(contrast(p.textOnAccent, p.accentFill) >= 4.5);
            QVERIFY(contrast(p.textOnAccent, p.danger) >= 4.5);
        }
    }

    void logoFollowsTheTheme() {
        ThemeManager theme(nullptr);
        QCOMPARE(theme.logoHorizontal(), QStringLiteral("qrc:/brand/logo/reeframe-horizontal-color-on-dark.svg"));
        theme.applyPreset(QStringLiteral("light"));
        QCOMPARE(theme.logoSymbolSmall(), QStringLiteral("qrc:/brand/logo/reeframe-symbol-small-color-on-light.svg"));
        theme.applyPreset(QStringLiteral("high-contrast"));
        QCOMPARE(theme.logoWordmark(), QStringLiteral("qrc:/brand/logo/reeframe-wordmark-color-on-dark.svg"));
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
