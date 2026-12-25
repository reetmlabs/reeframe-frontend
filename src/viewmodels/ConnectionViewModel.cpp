// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ConnectionViewModel.h"

#include "AppDatabase.h"
#include "CoordinatorManager.h"
#include "SiteManager.h"

#include <QLocale>
#include <utility>
#include <QUrl>

namespace {
const QString kMigrationDismissedKey = QStringLiteral("connection.migration_dismissed");
}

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

    // An older version may have left direct sites next to a Coordinator, or
    // several Coordinators. Coordinator mode with the first one stays; the
    // rest is set aside, not deleted, and named once.
    m_migration = m_coordinators->isCoordinatorMode() &&
                  (!m_sites->storedDirectSiteNames().isEmpty() ||
                   !m_coordinators->setAsideUrls().isEmpty()) &&
                  m_db->preference(kMigrationDismissedKey) != QLatin1String("1");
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
    if (m_confirmAction == QLatin1String("toDirect")) {
        QString text =
            tr("This signs you out of Coordinator %1 and removes its site list from this app.")
                .arg(coordinatorName());
        if (!direct.isEmpty())
            text += ' ' + tr("The direct sites set aside earlier come back: %1.")
                              .arg(locale.createSeparatedList(direct));
        return text + ' ' + nothingDeleted;
    }
    if (m_confirmAction == QLatin1String("toCoordinator"))
        return tr("This removes these direct sites and their sign-ins from this app: %1.")
                   .arg(locale.createSeparatedList(direct)) +
               ' ' + nothingDeleted;
    if (m_confirmAction == QLatin1String("changeCoordinator")) {
        QString text = tr("This signs you out of Coordinator %1 and removes it and its site list "
                          "from this app.")
                           .arg(coordinatorName());
        if (!direct.isEmpty())
            text += ' ' + tr("The direct sites set aside earlier are removed too: %1.")
                              .arg(locale.createSeparatedList(direct));
        return text + ' ' + nothingDeleted;
    }
    return {};
}

QString ConnectionViewModel::migrationText() const {
    if (!m_migration)
        return {};
    const QLocale locale;
    QStringList parts;
    const QStringList direct = m_sites->storedDirectSiteNames();
    if (!direct.isEmpty())
        parts << tr("the direct sites %1").arg(locale.createSeparatedList(direct));
    const QStringList others = m_coordinators->setAsideUrls();
    if (!others.isEmpty())
        parts << tr("the Coordinators %1").arg(locale.createSeparatedList(others));
    return tr("This app now connects in one way only. It kept Coordinator %1 and set aside, "
              "without deleting, %2.")
        .arg(coordinatorName(), locale.createSeparatedList(parts));
}

bool ConnectionViewModel::migrationCanSwitch() const {
    return m_migration && !m_sites->storedDirectSiteNames().isEmpty();
}

void ConnectionViewModel::dismissMigration() {
    if (!m_migration)
        return;
    m_migration = false;
    m_db->setPreference(kMigrationDismissedKey, QStringLiteral("1"));
    m_coordinators->clearSetAside();
    emit migrationChanged();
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
        // The direct sites an older version set aside come back with it.
        m_coordinators->removeAll();
        m_coordinators->clearSetAside();
        setPendingAdd(m_sites->rowCount() == 0 ? QStringLiteral("site") : QString());
    } else {
        if (action == QLatin1String("changeCoordinator"))
            m_coordinators->removeAll();
        m_coordinators->clearSetAside();
        m_sites->forgetDirectSites();
        setPendingAdd(QStringLiteral("coordinator"));
    }
    if (m_migration) {
        m_migration = false;
        m_db->setPreference(kMigrationDismissedKey, QStringLiteral("1"));
        emit migrationChanged();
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
