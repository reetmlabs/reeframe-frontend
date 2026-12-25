// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "MultiSiteViewModel.h"

#include "ApiError.h"
#include "BackendClient.h"
#include "CoordinatorManager.h"
#include "SiteManager.h"
#include "TileLayoutModel.h"

#include <QDesktopServices>
#include <QJsonObject>
#include <QPointer>
#include <QRestReply>
#include <QSet>
#include <QUrl>

MultiSiteViewModel::MultiSiteViewModel(SiteManager* sites, CoordinatorManager* coordinators,
                                       QObject* parent)
    : QObject(parent), m_sites(sites), m_coordinators(coordinators) {
    connect(m_sites, &SiteManager::countChanged, this, &MultiSiteViewModel::refreshEditions);
    // A new site gets its node, and so its client, after the row itself.
    connect(m_sites, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex&, const QModelIndex&, const QList<int>& roles) {
                if (roles.contains(SiteManager::SiteNodeCountRole))
                    refreshEditions();
            });
    connect(m_coordinators, &CoordinatorManager::modeChanged, this, [this] {
        m_editions.clear();
        emit editionsChanged();
        emit gridChanged();
        refreshEditions();
    });
    connect(this, &MultiSiteViewModel::editionsChanged, this, &MultiSiteViewModel::gridChanged);
    refreshEditions();
}

QString MultiSiteViewModel::labelText() const { return tr("Pro Feature, for testing only"); }

QStringList MultiSiteViewModel::unique(const QStringList& ids) {
    QStringList out;
    for (const QString& id : ids)
        if (!id.isEmpty() && !out.contains(id))
            out.append(id);
    return out;
}

bool MultiSiteViewModel::allows(const QStringList& siteIds) const {
    const QStringList ids = unique(siteIds);
    if (ids.size() <= kDirectSiteLimit || m_coordinators->isCoordinatorMode())
        return true;
    for (const QString& id : ids)
        if (m_editions.value(id) != QLatin1String("pro"))
            return false;
    return true;
}

bool MultiSiteViewModel::showsTestingLabel(const QStringList& siteIds) const {
    const QStringList ids = unique(siteIds);
    if (ids.size() < 2 || m_coordinators->isCoordinatorMode())
        return false;
    for (const QString& id : ids)
        if (m_editions.value(id) != QLatin1String("pro"))
            return true;
    return false;
}

QString MultiSiteViewModel::refusalFor(const QStringList& siteIds) const {
    if (allows(siteIds))
        return {};
    return tr("Working on more than %1 sites in one step needs Reeframe Pro on every site "
              "involved.")
        .arg(kDirectSiteLimit);
}

void MultiSiteViewModel::setGridSiteIds(const QStringList& ids) {
    const QStringList cleaned = unique(ids);
    if (cleaned == m_gridSiteIds)
        return;
    m_gridSiteIds = cleaned;
    emit gridChanged();
}

bool MultiSiteViewModel::addToGrid(const QString& siteId) {
    if (siteId.isEmpty() || m_gridSiteIds.contains(siteId)) {
        dismissNotice();
        return true;
    }
    QStringList next = m_gridSiteIds;
    next.append(siteId);
    return tryGrid(next);
}

bool MultiSiteViewModel::tryGrid(const QStringList& siteIds) {
    // Only a site the grid doesn't show yet can pass the limit.
    bool addsASite = false;
    for (const QString& id : siteIds)
        addsASite = addsASite || (!id.isEmpty() && !m_gridSiteIds.contains(id));
    if (addsASite && !allows(siteIds)) {
        m_noticeText = refusalFor(siteIds);
        emit noticeChanged();
        return false;
    }
    dismissNotice();
    setGridSiteIds(siteIds);
    return true;
}

void MultiSiteViewModel::followLayout(TileLayoutModel* layout) {
    connect(layout, &TileLayoutModel::layoutChanged, this,
            [this, layout] { setGridSiteIds(layout->siteIds()); });
    // A layout loaded for another site starts without the last refusal.
    connect(layout, &TileLayoutModel::activeProfileChanged, this,
            &MultiSiteViewModel::dismissNotice);
    setGridSiteIds(layout->siteIds());
}

void MultiSiteViewModel::dismissNotice() {
    if (m_noticeText.isEmpty())
        return;
    m_noticeText.clear();
    emit noticeChanged();
}

QString MultiSiteViewModel::learnMoreUrl() const { return ApiError::productPageUrl(); }

void MultiSiteViewModel::learnMore() { QDesktopServices::openUrl(QUrl(learnMoreUrl())); }

void MultiSiteViewModel::setEdition(const QString& siteId, const QString& edition) {
    if (m_editions.value(siteId) == edition)
        return;
    m_editions.insert(siteId, edition);
    emit editionsChanged();
}

void MultiSiteViewModel::refreshEditions() {
    if (m_coordinators->isCoordinatorMode())
        return;
    for (int row = 0; row < m_sites->rowCount(); ++row) {
        const QString siteId =
            m_sites->data(m_sites->index(row), SiteManager::SiteIdRole).toString();
        BackendClient* client = m_sites->clientForSite(siteId);
        if (!client)
            continue;
        // Asked again whenever the site signs in or out.
        connect(client, &BackendClient::sessionChanged, this,
                &MultiSiteViewModel::refreshEditions, Qt::UniqueConnection);
        if (!client->hasSession()) {
            setEdition(siteId, {});
            continue;
        }
        QPointer<BackendClient> guard(client);
        client->get(QStringLiteral("/system/license"), this, [this, siteId, guard](QRestReply& reply) {
            if (!guard)
                return;
            const auto doc = reply.isSuccess() ? reply.readJson() : std::nullopt;
            setEdition(siteId, doc ? doc->object().value(QLatin1String("edition")).toString()
                                   : QString());
        });
    }
}
