// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QObject>
#include <QSystemTrayIcon>

#include <functional>

class QMenu;
class QAction;
class QQuickWindow;

class TrayManager : public QObject {
    Q_OBJECT

  public:
    explicit TrayManager(QQuickWindow* window, QObject* parent = nullptr);

    void setAlertBadge(bool active);
    // A desktop notification, where the desktop offers a tray.
    void notify(const QString& title, const QString& body);
    // Asked before quitting; false means wait: the window shows, and the
    // guard quits later itself.
    void setQuitGuard(std::function<bool()> guard) { m_quitGuard = std::move(guard); }

  protected:
    bool eventFilter(QObject* obj, QEvent* event) override;

  private slots:
    void onActivated(QSystemTrayIcon::ActivationReason reason);
    void onShowHide();

  private:
    /* ----- helpers ----- */
    void buildMenu();
    void updateIcon();
    void syncShowHideLabel();
    void requestQuit();

    /* ----- state ----- */
    QQuickWindow* m_window;
    QSystemTrayIcon* m_tray;
    QMenu* m_menu;
    QAction* m_showHideAction;
    bool m_alertBadge = false;
    bool m_trayAvailable = false;
    std::function<bool()> m_quitGuard;
};
