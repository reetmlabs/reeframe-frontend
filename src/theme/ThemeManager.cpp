// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "ThemeManager.h"

#include <QFontDatabase>
#include <QJSEngine>

ThemeManager::ThemeManager(QObject* parent) : QObject(parent) {
    m_p = darkPalette();
    m_preset = QStringLiteral("dark");
}

ThemeManager* ThemeManager::create(QQmlEngine*, QJSEngine*) {
    QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
    return instance();
}

ThemeManager* ThemeManager::instance() {
    static ThemeManager s_instance(nullptr);
    return &s_instance;
}

bool ThemeManager::loadFonts() {
    bool all = true;
    for (const char* face : {"Regular", "Medium", "SemiBold"}) {
        const QString path = QStringLiteral(":/fonts/Inter-%1.ttf").arg(QLatin1String(face));
        all = QFontDatabase::addApplicationFont(path) >= 0 && all;
    }
    return all;
}

QFont ThemeManager::appFont() const {
    QFont font(fontFamily());
    font.setPixelSize(fontM());
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}

void ThemeManager::applyPreset(const QString& name) {
    if (name == QStringLiteral("dark"))
        m_p = darkPalette();
    else if (name == QStringLiteral("light"))
        m_p = lightPalette();
    else if (name == QStringLiteral("high-contrast"))
        m_p = highContrastPalette();
    else
        return;
    m_preset = name;
    emit themeChanged();
}

qreal ThemeManager::scaleForScreen(const QSize& logicalSize) {
    // Large monitors at 100 % desktop scaling show the same pixel sizes much
    // smaller to the eye, so text and targets grow a step on wide screens.
    const int w = logicalSize.width();
    if (w >= 3200)
        return 1.25;
    if (w >= 2400)
        return 1.125;
    return 1.0;
}

void ThemeManager::setScreenSize(const QSize& logicalSize) {
    const qreal s = scaleForScreen(logicalSize);
    if (qFuzzyCompare(s, m_screenScale))
        return;
    m_screenScale = s;
    emit scaleChanged();
}

void ThemeManager::setInterfaceSize(int size) {
    size = qBound(0, size, 2);
    if (size == m_interfaceSize)
        return;
    m_interfaceSize = size;
    emit scaleChanged();
}

qreal ThemeManager::interfaceFactor() const {
    switch (m_interfaceSize) {
    case 0:
        return 0.9;
    case 2:
        return 1.15;
    default:
        return 1.0;
    }
}

QColor ThemeManager::soft(QColor c) const {
    c.setAlphaF(m_preset == QStringLiteral("high-contrast") ? 0.25 : (m_p.dark ? 0.16 : 0.10));
    return c;
}

QString ThemeManager::logo(const char* cut) const {
    return QStringLiteral("qrc:/brand/logo/reeframe-%1-color-on-%2.svg")
        .arg(QLatin1String(cut), m_p.dark ? QLatin1String("dark") : QLatin1String("light"));
}

static QColor alpha(const char* hex, qreal a) {
    QColor c(QString::fromLatin1(hex));
    c.setAlphaF(a);
    return c;
}

// The brand palette is background, text, coral and lime: #15171A, #ECEDEA,
// #FF7F5C, #C2E04A on dark and #F4F4F2, #1B1E22, #D94F2B, #B2D42A on light.
// Surfaces, lines and quieter text are steps between background and text.
// Text and status colors reach 4.5:1 on every surface, lines and focus 3:1.
ThemeManager::Palette ThemeManager::darkPalette() {
    Palette p;
    p.bgApp = QColor("#0F1113");
    p.bgPanel = QColor("#1B1E22");
    p.bgWork = QColor("#15171A");
    p.bgRaised = QColor("#22252A");
    p.bgHover = QColor("#2A2E34");
    p.bgSelected = alpha("#FF7F5C", 0.16);
    p.bgVideo = QColor("#000000");
    p.border = QColor("#2F3339");
    p.borderStrong = QColor("#41464E");
    p.textPrimary = QColor("#ECEDEA");
    p.textSecondary = QColor("#AEB0AB");
    p.textTertiary = QColor("#979A95");
    p.textDisabled = QColor("#575B60");
    p.textOnAccent = QColor("#15171A");
    p.accent = QColor("#FF7F5C");
    p.accentFill = QColor("#FF7F5C");
    // Lime stands apart from the coral accent and from video.
    p.focus = QColor("#C2E04A");
    // Danger leans to rose and warning to yellow, so neither reads as the accent.
    p.danger = QColor("#FF6680");
    p.warning = QColor("#F2C14E");
    p.ok = QColor("#4CC38A");
    p.dark = true;
    return p;
}

// On light the brand coral #D94F2B reaches only 3.7:1, so text, links and
// filled buttons use a deeper step of the same hue. Lime is too pale for text
// or lines on light; focus is the text color instead.
ThemeManager::Palette ThemeManager::lightPalette() {
    Palette p;
    p.bgApp = QColor("#E6E7E3");
    p.bgPanel = QColor("#FCFCFA");
    p.bgWork = QColor("#F4F4F2");
    p.bgRaised = QColor("#FFFFFF");
    p.bgHover = QColor("#EAEBE7");
    p.bgSelected = alpha("#D94F2B", 0.12);
    p.bgVideo = QColor("#000000");
    p.border = QColor("#D8D9D4");
    p.borderStrong = QColor("#B9BBB5");
    p.textPrimary = QColor("#1B1E22");
    p.textSecondary = QColor("#4E5258");
    p.textTertiary = QColor("#5F636A");
    p.textDisabled = QColor("#A3A6AA");
    p.textOnAccent = QColor("#FFFFFF");
    p.accent = QColor("#B03E20");
    p.accentFill = QColor("#B03E20");
    p.focus = QColor("#1B1E22");
    p.danger = QColor("#C21F3A");
    p.warning = QColor("#875B00");
    p.ok = QColor("#156E3E");
    p.dark = false;
    return p;
}

ThemeManager::Palette ThemeManager::highContrastPalette() {
    Palette p;
    p.bgApp = QColor("#000000");
    p.bgPanel = QColor("#000000");
    p.bgWork = QColor("#000000");
    p.bgRaised = QColor("#0A0A0A");
    p.bgHover = QColor("#1A1A1A");
    p.bgSelected = alpha("#FF7F5C", 0.30);
    p.bgVideo = QColor("#000000");
    p.border = QColor("#FFFFFF");
    p.borderStrong = QColor("#FFFFFF");
    p.textPrimary = QColor("#FFFFFF");
    p.textSecondary = QColor("#FFFFFF");
    p.textTertiary = QColor("#D0D0D0");
    p.textDisabled = QColor("#8C8C8C");
    p.textOnAccent = QColor("#000000");
    p.accent = QColor("#FF7F5C");
    p.accentFill = QColor("#FF7F5C");
    p.focus = QColor("#FFE14D");
    p.danger = QColor("#FF6680");
    p.warning = QColor("#FFD400");
    p.ok = QColor("#4CFF8A");
    p.dark = true;
    return p;
}
