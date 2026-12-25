// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class OverlayPrefs;

// The Settings screen's state: which tab is open and a draft of the overlay
// and tile header settings. Edits change only the draft until apply() saves
// it to OverlayPrefs; reset() discards them.
class SettingsViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(OverlayPrefs* prefs READ prefs WRITE setPrefs NOTIFY prefsChanged)
    Q_PROPERTY(int currentTab MEMBER m_currentTab NOTIFY currentTabChanged)

    // Overlay slots: "none", "timestamp", "location" or "custom", with the
    // custom text for each.
    Q_PROPERTY(QString slotTl MEMBER m_slotTl NOTIFY slotTlChanged)
    Q_PROPERTY(QString slotTc MEMBER m_slotTc NOTIFY slotTcChanged)
    Q_PROPERTY(QString slotTr MEMBER m_slotTr NOTIFY slotTrChanged)
    Q_PROPERTY(QString slotBl MEMBER m_slotBl NOTIFY slotBlChanged)
    Q_PROPERTY(QString slotBc MEMBER m_slotBc NOTIFY slotBcChanged)
    Q_PROPERTY(QString slotBr MEMBER m_slotBr NOTIFY slotBrChanged)
    Q_PROPERTY(QString customTl MEMBER m_customTl NOTIFY customTlChanged)
    Q_PROPERTY(QString customTc MEMBER m_customTc NOTIFY customTcChanged)
    Q_PROPERTY(QString customTr MEMBER m_customTr NOTIFY customTrChanged)
    Q_PROPERTY(QString customBl MEMBER m_customBl NOTIFY customBlChanged)
    Q_PROPERTY(QString customBc MEMBER m_customBc NOTIFY customBcChanged)
    Q_PROPERTY(QString customBr MEMBER m_customBr NOTIFY customBrChanged)
    Q_PROPERTY(int fontSize MEMBER m_fontSize NOTIFY fontSizeChanged)
    // Only "#rrggbb" is taken. Other text is ignored, and textColorChanged
    // is still emitted so a field showing it reverts to the kept color.
    Q_PROPERTY(QString textColor READ textColor WRITE setTextColor NOTIFY textColorChanged)
    Q_PROPERTY(double bgOpacity MEMBER m_bgOpacity NOTIFY bgOpacityChanged)
    Q_PROPERTY(bool headerShowClose MEMBER m_headerShowClose NOTIFY headerShowCloseChanged)
    Q_PROPERTY(bool headerShowExpand MEMBER m_headerShowExpand NOTIFY headerShowExpandChanged)
    Q_PROPERTY(QString siteBadge MEMBER m_siteBadge NOTIFY siteBadgeChanged)
    // The Site badge on tiles choices: [{value, label}].
    Q_PROPERTY(QVariantList siteBadgeOptions READ siteBadgeOptions CONSTANT)

  public:
    explicit SettingsViewModel(QObject* parent = nullptr);

    OverlayPrefs* prefs() const { return m_prefs; }
    // Also loads the draft from the new prefs.
    void setPrefs(OverlayPrefs* prefs);

    QString textColor() const { return m_textColor; }
    void setTextColor(const QString& color);
    QVariantList siteBadgeOptions() const;

    // Copies the draft into prefs, which saves it.
    Q_INVOKABLE void apply();
    // Replaces the draft with what prefs holds.
    Q_INVOKABLE void reset();

  signals:
    void prefsChanged();
    void currentTabChanged();
    void slotTlChanged();
    void slotTcChanged();
    void slotTrChanged();
    void slotBlChanged();
    void slotBcChanged();
    void slotBrChanged();
    void customTlChanged();
    void customTcChanged();
    void customTrChanged();
    void customBlChanged();
    void customBcChanged();
    void customBrChanged();
    void fontSizeChanged();
    void textColorChanged();
    void bgOpacityChanged();
    void headerShowCloseChanged();
    void headerShowExpandChanged();
    void siteBadgeChanged();

  private:
    QPointer<OverlayPrefs> m_prefs;
    int m_currentTab = 0;
    QString m_slotTl, m_slotTc, m_slotTr, m_slotBl, m_slotBc, m_slotBr;
    QString m_customTl, m_customTc, m_customTr, m_customBl, m_customBc, m_customBr;
    int m_fontSize = 10;
    QString m_textColor = QStringLiteral("#ffffff");
    double m_bgOpacity = 0.55;
    bool m_headerShowClose = true;
    bool m_headerShowExpand = true;
    QString m_siteBadge = QStringLiteral("auto");
};
