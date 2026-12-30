// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QColor>
#include <QFont>
#include <QObject>
#include <QSize>
#include <QStringList>
#include <QtQml/qqml.h>

// Exposed to QML as the singleton "Theme".
//
// Colors come from one of three palettes (dark, light, high-contrast).
// Every size (spacing, fonts, radii, bars, panels) is a base value times
// `scale`, so the same layout stays readable from a laptop to a large monitor.
// `scale` is the screen's own factor (from its logical size) times the
// interface size the user picked.
class ThemeManager : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Theme)
    QML_SINGLETON

#define THEME_COLOR(name) Q_PROPERTY(QColor name READ name NOTIFY themeChanged)
    // Surfaces
    THEME_COLOR(bgApp)
    THEME_COLOR(bgPanel)
    THEME_COLOR(bgWork)
    THEME_COLOR(bgRaised)
    THEME_COLOR(bgHover)
    THEME_COLOR(bgSelected)
    THEME_COLOR(bgVideo)
    // Lines
    THEME_COLOR(border)
    THEME_COLOR(borderStrong)
    // Text
    THEME_COLOR(textPrimary)
    THEME_COLOR(textSecondary)
    THEME_COLOR(textTertiary)
    THEME_COLOR(textDisabled)
    THEME_COLOR(textOnAccent)
    // Accent and status
    THEME_COLOR(accent)
    THEME_COLOR(accentFill)
    THEME_COLOR(focus)
    THEME_COLOR(danger)
    THEME_COLOR(warning)
    THEME_COLOR(ok)
    THEME_COLOR(dangerSoft)
    THEME_COLOR(warningSoft)
    THEME_COLOR(okSoft)
    // Older names, still used by screens that are not redrawn yet.
    THEME_COLOR(surface)
    THEME_COLOR(surfaceAlt)
    THEME_COLOR(surfaceHover)
    THEME_COLOR(surfaceCard)
    THEME_COLOR(accentHover)
    THEME_COLOR(highlight)
    THEME_COLOR(highlightHover)
    THEME_COLOR(borderHover)
    THEME_COLOR(focusRing)
    THEME_COLOR(success)
    THEME_COLOR(error)
    THEME_COLOR(info)
#undef THEME_COLOR

    Q_PROPERTY(qreal scale READ scale NOTIFY scaleChanged)
    Q_PROPERTY(qreal screenScale READ screenScale NOTIFY scaleChanged)
    // 0 compact, 1 default, 2 comfortable.
    Q_PROPERTY(int interfaceSize READ interfaceSize WRITE setInterfaceSize NOTIFY scaleChanged)

#define THEME_SIZE(name) Q_PROPERTY(int name READ name NOTIFY scaleChanged)
    THEME_SIZE(spaceXs)
    THEME_SIZE(spaceS)
    THEME_SIZE(spaceM)
    THEME_SIZE(spaceL)
    THEME_SIZE(spaceXl)
    THEME_SIZE(space2xl)
    THEME_SIZE(space3xl)
    THEME_SIZE(radiusS)
    THEME_SIZE(radiusM)
    THEME_SIZE(radiusL)
    THEME_SIZE(fontXs)
    THEME_SIZE(fontS)
    THEME_SIZE(fontM)
    THEME_SIZE(fontL)
    THEME_SIZE(fontXl)
    THEME_SIZE(font2xl)
    THEME_SIZE(iconS)
    THEME_SIZE(iconM)
    THEME_SIZE(iconL)
    THEME_SIZE(rowHeight)
    THEME_SIZE(controlHeight)
    THEME_SIZE(topBarHeight)
    THEME_SIZE(statusBarHeight)
    THEME_SIZE(railWidth)
    THEME_SIZE(sidePanelWidth)
    THEME_SIZE(inspectorWidth)
    THEME_SIZE(timelineHeight)
    THEME_SIZE(timelineCollapsedHeight)
    THEME_SIZE(sidebarWidth)
    THEME_SIZE(sidebarCollapsedWidth)
#undef THEME_SIZE

    Q_PROPERTY(int durationFast READ durationFast CONSTANT)
    Q_PROPERTY(int durationNormal READ durationNormal CONSTANT)
    Q_PROPERTY(int durationSlow READ durationSlow CONSTANT)

    Q_PROPERTY(QString fontFamily READ fontFamily CONSTANT)
    Q_PROPERTY(QString currentPreset READ currentPreset NOTIFY themeChanged)
    Q_PROPERTY(QStringList presets READ presets CONSTANT)
    Q_PROPERTY(bool isDark READ isDark NOTIFY themeChanged)

    // The brand logo in the colors for the current theme. The small cuts have
    // thicker lines and are for heights of 16 to 31 px; the others from 32 px.
    Q_PROPERTY(QString logoSymbol READ logoSymbol NOTIFY themeChanged)
    Q_PROPERTY(QString logoSymbolSmall READ logoSymbolSmall NOTIFY themeChanged)
    Q_PROPERTY(QString logoHorizontal READ logoHorizontal NOTIFY themeChanged)
    Q_PROPERTY(QString logoHorizontalSmall READ logoHorizontalSmall NOTIFY themeChanged)
    Q_PROPERTY(QString logoWordmark READ logoWordmark NOTIFY themeChanged)

  public:
    struct Palette {
        QColor bgApp, bgPanel, bgWork, bgRaised, bgHover, bgSelected, bgVideo;
        QColor border, borderStrong;
        QColor textPrimary, textSecondary, textTertiary, textDisabled, textOnAccent;
        QColor accent, accentFill, focus, danger, warning, ok;
        bool dark = true;
    };

    // No default argument: QML must take the one instance from create().
    explicit ThemeManager(QObject* parent);
    static ThemeManager* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);
    static ThemeManager* instance();

    // Registers the bundled Inter faces. Returns false if any is missing.
    static bool loadFonts();
    // The application font: Inter at the body size of the current scale.
    QFont appFont() const;

    Q_INVOKABLE void applyPreset(const QString& name);
    Q_INVOKABLE void resetToDefault() { applyPreset(QStringLiteral("dark")); }

    // The factor a screen of this logical size gets before the user's choice.
    static qreal scaleForScreen(const QSize& logicalSize);
    Q_INVOKABLE void setScreenSize(const QSize& logicalSize);

    QColor bgApp() const { return m_p.bgApp; }
    QColor bgPanel() const { return m_p.bgPanel; }
    QColor bgWork() const { return m_p.bgWork; }
    QColor bgRaised() const { return m_p.bgRaised; }
    QColor bgHover() const { return m_p.bgHover; }
    QColor bgSelected() const { return m_p.bgSelected; }
    QColor bgVideo() const { return m_p.bgVideo; }
    QColor border() const { return m_p.border; }
    QColor borderStrong() const { return m_p.borderStrong; }
    QColor textPrimary() const { return m_p.textPrimary; }
    QColor textSecondary() const { return m_p.textSecondary; }
    QColor textTertiary() const { return m_p.textTertiary; }
    QColor textDisabled() const { return m_p.textDisabled; }
    QColor textOnAccent() const { return m_p.textOnAccent; }
    QColor accent() const { return m_p.accent; }
    QColor accentFill() const { return m_p.accentFill; }
    QColor focus() const { return m_p.focus; }
    QColor danger() const { return m_p.danger; }
    QColor warning() const { return m_p.warning; }
    QColor ok() const { return m_p.ok; }
    QColor dangerSoft() const { return soft(m_p.danger); }
    QColor warningSoft() const { return soft(m_p.warning); }
    QColor okSoft() const { return soft(m_p.ok); }

    QColor surface() const { return m_p.bgPanel; }
    QColor surfaceAlt() const { return m_p.bgWork; }
    QColor surfaceHover() const { return m_p.bgHover; }
    QColor surfaceCard() const { return m_p.bgRaised; }
    QColor accentHover() const { return m_p.dark ? m_p.accent.lighter(115) : m_p.accent.darker(110); }
    QColor highlight() const { return m_p.danger; }
    QColor highlightHover() const { return m_p.danger.lighter(115); }
    QColor borderHover() const { return m_p.borderStrong; }
    QColor focusRing() const { return m_p.focus; }
    QColor success() const { return m_p.ok; }
    QColor error() const { return m_p.danger; }
    QColor info() const { return m_p.accent; }

    qreal scale() const { return m_screenScale * interfaceFactor(); }
    qreal screenScale() const { return m_screenScale; }
    int interfaceSize() const { return m_interfaceSize; }
    void setInterfaceSize(int size);

    int spaceXs() const { return px(4); }
    int spaceS() const { return px(8); }
    int spaceM() const { return px(12); }
    int spaceL() const { return px(16); }
    int spaceXl() const { return px(24); }
    int space2xl() const { return px(32); }
    int space3xl() const { return px(48); }
    int radiusS() const { return px(4); }
    int radiusM() const { return px(6); }
    int radiusL() const { return px(8); }
    int fontXs() const { return px(11); }
    int fontS() const { return px(12); }
    int fontM() const { return px(13); }
    int fontL() const { return px(15); }
    int fontXl() const { return px(18); }
    int font2xl() const { return px(22); }
    int iconS() const { return px(16); }
    int iconM() const { return px(18); }
    int iconL() const { return px(20); }
    int rowHeight() const { return px(32); }
    int controlHeight() const { return px(30); }
    int topBarHeight() const { return px(44); }
    int statusBarHeight() const { return px(24); }
    int railWidth() const { return px(48); }
    int sidePanelWidth() const { return px(260); }
    int inspectorWidth() const { return px(320); }
    int timelineHeight() const { return px(72); }
    int timelineCollapsedHeight() const { return px(28); }
    int sidebarWidth() const { return px(220); }
    int sidebarCollapsedWidth() const { return railWidth(); }

    int durationFast() const { return 120; }
    int durationNormal() const { return 200; }
    int durationSlow() const { return 300; }

    QString fontFamily() const { return QStringLiteral("Inter"); }
    QString currentPreset() const { return m_preset; }
    QStringList presets() const {
        return {QStringLiteral("dark"), QStringLiteral("light"), QStringLiteral("high-contrast")};
    }
    bool isDark() const { return m_p.dark; }

    QString logoSymbol() const { return logo("symbol"); }
    QString logoSymbolSmall() const { return logo("symbol-small"); }
    QString logoHorizontal() const { return logo("horizontal"); }
    QString logoHorizontalSmall() const { return logo("horizontal-small"); }
    QString logoWordmark() const { return logo("wordmark"); }

    static Palette darkPalette();
    static Palette lightPalette();
    static Palette highContrastPalette();

  signals:
    void themeChanged();
    void scaleChanged();

  private:
    int px(int base) const { return qRound(base * scale()); }
    qreal interfaceFactor() const;
    QColor soft(QColor c) const;
    QString logo(const char* cut) const;

    Palette m_p;
    QString m_preset;
    qreal m_screenScale = 1.0;
    int m_interfaceSize = 1;
};
