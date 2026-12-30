// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ConnectionViewModel.h"

#include "AppDatabase.h"
#include "CoordinatorManager.h"
#include "SiteManager.h"

#include <QLocale>
#include <utility>
#include <QUrl>

ConnectionViewModel::ConnectionViewModel(AppDatabase* db, SiteManager* sites,
                                         CoordinatorManager* coordinators, QObject* parent)
    : QObject(parent), m_db(db), m_sites(sites), m_coordinators(coordinators) {
    connect(m_coordinators, &CoordinatorManager::modeChanged, this,
            &ConnectionViewModel::modeChanged);
    connect(m_sites, &SiteManager::countChanged, this, &ConnectionViewModel::modeChanged);
    connect(m_sites, &SiteManager::countChanged, this, &ConnectionViewModel::confirmChanged);
    connect(m_coordinators, &CoordinatorManager::endpointChecked, this,
            [this](const QString& url, const QString& message) {
                if (url != m_endpointUrl)
                    return;
                m_endpointChecking = false;
                m_endpointNotice = message;
                if (message.isEmpty())
                    m_endpointDialogOpen = false;
                emit endpointChanged();
            });
    connect(m_coordinators, &CoordinatorManager::signedOutAllDevices, this, [this] {
        m_signOutAllBusy = false;
        m_signOutAllOpen = false;
        m_signOutAllNotice.clear();
        emit signOutAllChanged();
    });
    connect(m_coordinators, &CoordinatorManager::signOutAllDevicesFailed, this,
            [this](const QString& message) {
                if (!m_signOutAllBusy)
                    return;
                m_signOutAllBusy = false;
                m_signOutAllNotice = tr("Couldn't sign out on all devices: %1").arg(message);
                emit signOutAllChanged();
            });
}

QString ConnectionViewModel::signOutAllText() const {
    return tr("This signs you out of Coordinator %1 on every device and app where you are "
              "signed in, this one included. Each of them has to sign in again.")
        .arg(coordinatorName());
}

void ConnectionViewModel::requestSignOutAllDevices() {
    if (!m_coordinators->hasSession())
        return;
    m_signOutAllOpen = true;
    m_signOutAllBusy = false;
    m_signOutAllNotice.clear();
    emit signOutAllChanged();
}

void ConnectionViewModel::confirmSignOutAllDevices() {
    if (!m_signOutAllOpen || m_signOutAllBusy)
        return;
    m_signOutAllBusy = true;
    m_signOutAllNotice.clear();
    emit signOutAllChanged();
    m_coordinators->signOutAllDevices();
}

void ConnectionViewModel::cancelSignOutAllDevices() {
    if (!m_signOutAllOpen)
        return;
    // The request, once sent, still finishes; only the dialog goes.
    m_signOutAllOpen = false;
    m_signOutAllBusy = false;
    m_signOutAllNotice.clear();
    emit signOutAllChanged();
}

QString ConnectionViewModel::mode() const {
    if (m_coordinators->isCoordinatorMode())
        return QStringLiteral("coordinator");
    return m_sites->rowCount() > 0 ? QStringLiteral("direct") : QStringLiteral("none");
}

QString ConnectionViewModel::coordinatorName() const {
    const QUrl url(m_coordinators->primaryUrl());
    return url.host().isEmpty() ? m_coordinators->primaryUrl() : url.host();
}

QString ConnectionViewModel::confirmTitle() const {
    if (m_confirmAction == QLatin1String("toDirect"))
        return tr("Switch to direct sites?");
    if (m_confirmAction == QLatin1String("toCoordinator"))
        return tr("Use a Coordinator instead?");
    if (m_confirmAction == QLatin1String("changeCoordinator"))
        return tr("Change Coordinator?");
    return {};
}

QString ConnectionViewModel::confirmText() const {
    const QLocale locale;
    const QStringList direct = m_sites->storedDirectSiteNames();
    const QString nothingDeleted = tr("Nothing is deleted on any server.");
    if (m_confirmAction == QLatin1String("toDirect"))
        return tr("This signs this app out of Coordinator %1 and removes its site list from this "
                  "app. Other devices stay signed in.")
                   .arg(coordinatorName()) +
               ' ' + nothingDeleted;
    if (m_confirmAction == QLatin1String("toCoordinator"))
        return tr("This removes these direct sites and their sign-ins from this app: %1.")
                   .arg(locale.createSeparatedList(direct)) +
               ' ' + nothingDeleted;
    if (m_confirmAction == QLatin1String("changeCoordinator"))
        return tr("This signs this app out of Coordinator %1 and removes it and its site list "
                  "from this app. Other devices stay signed in.")
                   .arg(coordinatorName()) +
               ' ' + nothingDeleted;
    return {};
}

void ConnectionViewModel::requestAddSite() {
    if (m_coordinators->isCoordinatorMode())
        return;
    setPendingAdd(QStringLiteral("site"));
}

void ConnectionViewModel::requestAddCoordinator() {
    const QString current = mode();
    if (current == QLatin1String("none"))
        setPendingAdd(QStringLiteral("coordinator"));
    else if (current == QLatin1String("direct"))
        askToConfirm(QStringLiteral("toCoordinator"));
    else
        openEndpointDialog();
}

void ConnectionViewModel::requestSwitchToDirect() {
    if (m_coordinators->isCoordinatorMode())
        askToConfirm(QStringLiteral("toDirect"));
}

void ConnectionViewModel::requestChangeCoordinator() {
    if (m_coordinators->isCoordinatorMode())
        askToConfirm(QStringLiteral("changeCoordinator"));
}

void ConnectionViewModel::askToConfirm(const QString& action) {
    m_confirmAction = action;
    emit confirmChanged();
}

void ConnectionViewModel::cancelSwitch() {
    if (m_confirmAction.isEmpty())
        return;
    m_confirmAction.clear();
    emit confirmChanged();
}

void ConnectionViewModel::confirmSwitch() {
    const QString action = std::exchange(m_confirmAction, {});
    if (action.isEmpty())
        return;
    emit confirmChanged();
    if (action == QLatin1String("toDirect")) {
        m_coordinators->removeAll();
        setPendingAdd(QStringLiteral("site"));
    } else {
        if (action == QLatin1String("changeCoordinator"))
            m_coordinators->removeAll();
        m_sites->forgetDirectSites();
        setPendingAdd(QStringLiteral("coordinator"));
    }
    emit modeChanged();
}

bool ConnectionViewModel::addCoordinator(const QString& url) {
    if (mode() == QLatin1String("direct")) {
        askToConfirm(QStringLiteral("toCoordinator"));
        return false;
    }
    if (!m_coordinators->addConnection(url))
        return false;
    clearPendingAdd();
    return true;
}

void ConnectionViewModel::setPendingAdd(const QString& what) {
    if (m_pendingAdd == what)
        return;
    m_pendingAdd = what;
    emit pendingAddChanged();
}

void ConnectionViewModel::clearPendingAdd() { setPendingAdd({}); }

void ConnectionViewModel::openEndpointDialog() {
    if (!m_coordinators->isCoordinatorMode())
        return;
    m_endpointDialogOpen = true;
    m_endpointChecking = false;
    m_endpointNotice.clear();
    emit endpointChanged();
}

void ConnectionViewModel::closeEndpointDialog() {
    if (!m_endpointDialogOpen)
        return;
    m_endpointDialogOpen = false;
    m_endpointChecking = false;
    m_endpointNotice.clear();
    m_endpointUrl.clear();
    emit endpointChanged();
}

void ConnectionViewModel::addEndpoint(const QString& url) {
    if (m_endpointChecking)
        return;
    m_endpointUrl = url.trimmed();
    while (m_endpointUrl.endsWith('/'))
        m_endpointUrl.chop(1);
    m_endpointChecking = true;
    m_endpointNotice.clear();
    emit endpointChanged();
    m_coordinators->addEndpoint(m_endpointUrl);
}

void ConnectionViewModel::removeEndpoint(const QString& url) {
    // The last endpoint goes only with the Coordinator, through its confirm.
    if (m_coordinators->rowCount() > 1)
        m_coordinators->removeConnection(url);
}
