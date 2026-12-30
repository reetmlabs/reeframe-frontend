// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "TrayManager.h"

#include <QPainter>

#include <QAction>
#include <QCoreApplication>
#include <QEvent>
#include <QIcon>
#include <QMenu>
#include <QQuickWindow>

/* ----- Construction ----- */

TrayManager::TrayManager(QQuickWindow* window, QObject* parent)
    : QObject(parent), m_window(window), m_tray(new QSystemTrayIcon(this)) {
    buildMenu();
    updateIcon();

    m_trayAvailable = QSystemTrayIcon::isSystemTrayAvailable();
    if (m_trayAvailable) {
        m_tray->show();
        connect(m_tray, &QSystemTrayIcon::activated, this, &TrayManager::onActivated);
    }

    // Intercept close: hide to tray if available, otherwise quit (no tray means no way to reopen).
    m_window->installEventFilter(this);
}

/* ----- Event filter ----- */

bool TrayManager::eventFilter(QObject* obj, QEvent* event) {
    if (obj == m_window && event->type() == QEvent::Close) {
        if (m_trayAvailable) {
            m_window->hide();
            syncShowHideLabel();
        } else {
            requestQuit();
        }
        return true;
    }
    return QObject::eventFilter(obj, event);
}

/* ----- Menu ----- */

void TrayManager::buildMenu() {
    m_menu = new QMenu();

    m_showHideAction = m_menu->addAction("Hide", this, &TrayManager::onShowHide);
    m_menu->addSeparator();
    m_menu->addAction("Quit", this, &TrayManager::requestQuit);

    m_tray->setContextMenu(m_menu);
}

void TrayManager::requestQuit() {
    if (!m_quitGuard || m_quitGuard()) {
        qApp->quit();
        return;
    }
    m_window->show();
    m_window->raise();
    m_window->requestActivate();
    syncShowHideLabel();
}

/* ----- Slots ----- */

void TrayManager::onActivated(QSystemTrayIcon::ActivationReason reason) {
    if (reason == QSystemTrayIcon::DoubleClick)
        onShowHide();
}

void TrayManager::onShowHide() {
    if (m_window->isVisible()) {
        m_window->hide();
    } else {
        m_window->show();
        m_window->raise();
        m_window->requestActivate();
    }
    syncShowHideLabel();
}

/* ----- Helpers ----- */

void TrayManager::syncShowHideLabel() {
    m_showHideAction->setText(m_window->isVisible() ? "Hide" : "Show");
}

void TrayManager::updateIcon() {
    QIcon icon;
    for (const int size : {16, 24, 32, 48, 256})
        icon.addFile(QStringLiteral(":/brand/icons/reeframe-%1.png").arg(size), QSize(size, size));
    if (icon.isNull())
        icon = QIcon::fromTheme("camera-video", QIcon::fromTheme("video-display"));
    // A red dot in the corner while something needs attention.
    if (m_alertBadge) {
        QIcon dotted;
        for (const int size : {16, 32, 48}) {
            QPixmap pixmap = icon.pixmap(size, size);
            QPainter painter(&pixmap);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(0xE5, 0x48, 0x4D));
            const qreal r = size * 0.22;
            painter.drawEllipse(QPointF(size - r - 1, r + 1), r, r);
            painter.end();
            dotted.addPixmap(pixmap);
        }
        icon = dotted;
    }
    m_tray->setIcon(icon);
    m_tray->setToolTip(m_alertBadge ? tr("Reeframe: events need attention") : QStringLiteral("Reeframe VMS"));
}

/* ----- Public API ----- */

void TrayManager::notify(const QString& title, const QString& body) {
    if (m_trayAvailable && QSystemTrayIcon::supportsMessages())
        m_tray->showMessage(title, body, QSystemTrayIcon::Information, 6000);
}

void TrayManager::setAlertBadge(bool active) {
    if (m_alertBadge == active)
        return;
    m_alertBadge = active;
    updateIcon();
}
