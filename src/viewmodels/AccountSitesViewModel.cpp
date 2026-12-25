// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AccountSitesViewModel.h"

#include "BackendClient.h"
#include "SiteManager.h"

AccountSitesViewModel::AccountSitesViewModel(SiteManager* sites, QObject* parent)
    : QAbstractListModel(parent), m_sites(sites) {
    connect(sites, &QAbstractItemModel::modelReset, this, &AccountSitesViewModel::rebuild);
    connect(sites, &QAbstractItemModel::rowsInserted, this, &AccountSitesViewModel::rebuild);
    connect(sites, &QAbstractItemModel::rowsRemoved, this, &AccountSitesViewModel::rebuild);
    connect(sites, &QAbstractItemModel::dataChanged, this, &AccountSitesViewModel::rebuild);
    connect(sites, &SiteManager::activeSiteChanged, this, &AccountSitesViewModel::changed);
    rebuild();
}

int AccountSitesViewModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() || !m_sites ? 0 : m_sites->rowCount();
}

bool AccountSitesViewModel::signedIn(int row) const {
    const QString siteId = m_sites->index(row).data(SiteManager::SiteIdRole).toString();
    const BackendClient* client = m_sites->clientForSite(siteId);
    return client && client->hasSession() && !client->tokenRejected();
}

QVariant AccountSitesViewModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rowCount())
        return {};
    const QModelIndex site = m_sites->index(index.row());
    const QString siteId = site.data(SiteManager::SiteIdRole).toString();
    switch (role) {
    case SiteIdRole:
        return siteId;
    case SiteNameRole:
        return site.data(SiteManager::SiteNameRole);
    case SiteSignedInRole:
        return signedIn(index.row());
    case SiteStateTextRole: {
        const BackendClient* client = m_sites->clientForSite(siteId);
        if (!client || client->status() == BackendClient::Status::Error)
            return tr("Offline");
        if (signedIn(index.row()))
            return client->username().isEmpty() ? tr("Signed in")
                                                : tr("Signed in as %1").arg(client->username());
        return tr("Not signed in");
    }
    case SiteActiveRole:
        return siteId == m_sites->activeSiteId();
    default:
        return {};
    }
}

QHash<int, QByteArray> AccountSitesViewModel::roleNames() const {
    return {{SiteIdRole, "siteId"},
            {SiteNameRole, "siteName"},
            {SiteSignedInRole, "siteSignedIn"},
            {SiteStateTextRole, "siteStateText"},
            {SiteActiveRole, "siteActive"}};
}

int AccountSitesViewModel::missingCount() const {
    int n = 0;
    for (int row = 0; row < rowCount(); ++row)
        if (!signedIn(row))
            ++n;
    return n;
}

QString AccountSitesViewModel::summaryText() const {
    const int total = rowCount();
    if (total == 0)
        return {};
    const int in = total - missingCount();
    return total == 1 ? (in == 1 ? tr("Signed in to 1 site") : tr("Not signed in to the site"))
                      : tr("Signed in to %1 of %2 sites").arg(in).arg(total);
}

void AccountSitesViewModel::rebuild() {
    // A site's client is replaced when it gets a node or a session changes
    // hands, so the connections follow the current clients.
    for (const auto& c : std::as_const(m_clientConnections))
        disconnect(c);
    m_clientConnections.clear();
    beginResetModel();
    endResetModel();
    for (int row = 0; row < rowCount(); ++row) {
        BackendClient* client =
            m_sites->clientForSite(m_sites->index(row).data(SiteManager::SiteIdRole).toString());
        if (!client)
            continue;
        m_clientConnections << connect(client, &BackendClient::sessionChanged, this,
                                       &AccountSitesViewModel::changed)
                            << connect(client, &BackendClient::statusChanged, this,
                                       &AccountSitesViewModel::changed)
                            << connect(client, &BackendClient::tokenRejectedChanged, this,
                                       &AccountSitesViewModel::changed);
    }
    emit countChanged();
    emit stateChanged();
}

void AccountSitesViewModel::changed() {
    if (rowCount() > 0)
        emit dataChanged(index(0), index(rowCount() - 1));
    emit stateChanged();
}
