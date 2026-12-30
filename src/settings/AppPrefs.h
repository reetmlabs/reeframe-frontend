// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class AppDatabase;
class ThemeManager;

// This computer's app preferences that aren't about tiles: look, playback
// steps and notifications. Each change is saved at once.
class AppPrefs : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(AppPrefs)
    QML_SINGLETON
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY changed)
    // 0 small, 1 default, 2 large.
    Q_PROPERTY(int interfaceSize READ interfaceSize WRITE setInterfaceSize NOTIFY changed)
    Q_PROPERTY(bool nameStrip READ nameStrip WRITE setNameStrip NOTIFY changed)
    // Seconds that Shift+Left and Shift+Right jump.
    Q_PROPERTY(int jumpSeconds READ jumpSeconds WRITE setJumpSeconds NOTIFY changed)
    Q_PROPERTY(bool notifyDesktop READ notifyDesktop WRITE setNotifyDesktop NOTIFY changed)
    Q_PROPERTY(bool notifySound READ notifySound WRITE setNotifySound NOTIFY changed)
    // Event type groups (EventTypes) that notify.
    Q_PROPERTY(QStringList notifyTypes READ notifyTypes WRITE setNotifyTypes NOTIFY changed)

  public:
    static AppPrefs* create(QQmlEngine*, QJSEngine*) { return QmlInstance<AppPrefs>::get(); }

    AppPrefs(AppDatabase* db, ThemeManager* theme, QObject* parent = nullptr);

    QString theme() const { return m_theme; }
    void setTheme(const QString& theme);
    int interfaceSize() const { return m_interfaceSize; }
    void setInterfaceSize(int size);
    bool nameStrip() const { return m_nameStrip; }
    void setNameStrip(bool on);
    int jumpSeconds() const { return m_jumpSeconds; }
    void setJumpSeconds(int seconds);
    bool notifyDesktop() const { return m_notifyDesktop; }
    void setNotifyDesktop(bool on);
    bool notifySound() const { return m_notifySound; }
    void setNotifySound(bool on);
    QStringList notifyTypes() const { return m_notifyTypes; }
    void setNotifyTypes(const QStringList& types);
    Q_INVOKABLE void setNotifyType(const QString& group, bool on);

  signals:
    void changed();

  private:
    void save(const QString& key, const QString& value);

    AppDatabase* m_db;
    QPointer<ThemeManager> m_themeManager;
    QString m_theme = QStringLiteral("dark");
    int m_interfaceSize = 1;
    bool m_nameStrip = true;
    int m_jumpSeconds = 10;
    bool m_notifyDesktop = true;
    bool m_notifySound = false;
    QStringList m_notifyTypes;
};
