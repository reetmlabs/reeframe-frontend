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

static QColor alpha(const char* hex, qreal a) {
    QColor c(QString::fromLatin1(hex));
    c.setAlphaF(a);
    return c;
}

ThemeManager::Palette ThemeManager::darkPalette() {
    Palette p;
    p.bgApp = QColor("#0F1012");
    p.bgPanel = QColor("#18191D");
    p.bgWork = QColor("#131417");
    p.bgRaised = QColor("#1F2126");
    p.bgHover = QColor("#262930");
    p.bgSelected = alpha("#4C8DFF", 0.16);
    p.bgVideo = QColor("#000000");
    p.border = QColor("#2B2E35");
    p.borderStrong = QColor("#3A3E46");
    p.textPrimary = QColor("#E8E9EB");
    p.textSecondary = QColor("#A2A6AE");
    p.textTertiary = QColor("#8A8F98");
    p.textDisabled = QColor("#4E525A");
    p.textOnAccent = QColor("#FFFFFF");
    p.accent = QColor("#4C8DFF");
    p.accentFill = QColor("#2F6FE0");
    p.focus = QColor("#4C8DFF");
    p.danger = QColor("#E5484D");
    p.warning = QColor("#F2A93B");
    p.ok = QColor("#3FB96B");
    p.dark = true;
    return p;
}

ThemeManager::Palette ThemeManager::lightPalette() {
    Palette p;
    p.bgApp = QColor("#E9EBEE");
    p.bgPanel = QColor("#FFFFFF");
    p.bgWork = QColor("#F4F5F7");
    p.bgRaised = QColor("#FFFFFF");
    p.bgHover = QColor("#EEF0F3");
    p.bgSelected = alpha("#2F6FE0", 0.10);
    p.bgVideo = QColor("#000000");
    p.border = QColor("#DCDFE4");
    p.borderStrong = QColor("#C3C7CE");
    p.textPrimary = QColor("#17181B");
    p.textSecondary = QColor("#555A63");
    p.textTertiary = QColor("#6B7079");
    p.textDisabled = QColor("#A9ADB4");
    p.textOnAccent = QColor("#FFFFFF");
    p.accent = QColor("#2F6FE0");
    p.accentFill = QColor("#2F6FE0");
    p.focus = QColor("#2F6FE0");
    p.danger = QColor("#D92D33");
    p.warning = QColor("#9A5B00");
    p.ok = QColor("#1A7F45");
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
    p.bgSelected = alpha("#6CB2FF", 0.30);
    p.bgVideo = QColor("#000000");
    p.border = QColor("#FFFFFF");
    p.borderStrong = QColor("#FFFFFF");
    p.textPrimary = QColor("#FFFFFF");
    p.textSecondary = QColor("#FFFFFF");
    p.textTertiary = QColor("#D0D0D0");
    p.textDisabled = QColor("#8C8C8C");
    p.textOnAccent = QColor("#000000");
    p.accent = QColor("#6CB2FF");
    p.accentFill = QColor("#6CB2FF");
    p.focus = QColor("#FFE14D");
    p.danger = QColor("#FF5A5F");
    p.warning = QColor("#FFD400");
    p.ok = QColor("#4CFF8A");
    p.dark = true;
    return p;
}
