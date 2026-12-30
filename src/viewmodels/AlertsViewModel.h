// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

class AppPrefs;
class BackendClient;
class CameraModel;
class CommandRegistry;
class EventsViewModel;
class ShellViewModel;
class SiteManager;
class ToastHub;


// Events that need attention on the active site, whatever area is open:
// the count for the status bar, the Events rail badge and the tray, and a
// note for each new one of the types chosen in Settings (an alert toast,
// or a desktop notification while the window is hidden).
class AlertsViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Alerts)
    QML_SINGLETON
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)

  public:
    static constexpr int kPollMs = 10000;
    static constexpr int kLimit = 100;

    static AlertsViewModel* create(QQmlEngine*, QJSEngine*) { return QmlInstance<AlertsViewModel>::get(); }

    AlertsViewModel(SiteManager* sites, CameraModel* cameras, AppPrefs* prefs, ToastHub* toasts,
                    CommandRegistry* commands, QObject* parent = nullptr);
    void setEvents(EventsViewModel* events, ShellViewModel* shell);
    // Desktop notifications go out only while this window is hidden.
    void setWindow(QWindow* window) { m_window = window; }

    int count() const { return m_count; }
    QString text() const;

    // Events with Needs attention.
    Q_INVOKABLE void open();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setIntervalForTest(int ms) { m_poll.setInterval(ms); }

  signals:
    void changed();
    void desktopNotify(const QString& title, const QString& body);

  private:
    BackendClient* client() const;
    void watchClient();
    void announce(const QList<QJsonObject>& fresh);
    QString sourceOf(const QJsonObject& event) const;

    QPointer<SiteManager> m_sites;
    QPointer<CameraModel> m_cameras;
    QPointer<AppPrefs> m_prefs;
    QPointer<ToastHub> m_toasts;
    QPointer<EventsViewModel> m_events;
    QPointer<ShellViewModel> m_shell;
    QPointer<QWindow> m_window;
    QPointer<BackendClient> m_client;
    QTimer m_poll;
    QSet<QString> m_seen;
    bool m_seeded = false;
    bool m_more = false;
    int m_count = 0;
    int m_generation = 0;
};
