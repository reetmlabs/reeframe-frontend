// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "SitesViewModel.h"

#include "ApiError.h"
#include "CoordinatorClient.h"
#include "CoordinatorManager.h"
#include "SiteManager.h"

#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRestReply>
#include <QUrl>

SitesViewModel::SitesViewModel(SiteManager* sites, CoordinatorManager* coordinators,
                               QObject* parent)
    : QObject(parent), m_sites(sites), m_coordinators(coordinators) {
    connect(m_coordinators, &CoordinatorManager::countChanged, this, &SitesViewModel::modeChanged);
    connect(m_coordinators, &CoordinatorManager::sessionsChanged, this,
            &SitesViewModel::modeChanged);
    connect(m_sites, &SiteManager::countChanged, this, &SitesViewModel::modeChanged);
    connect(m_sites, &SiteManager::countChanged, this, &SitesViewModel::checkProSite);
}

bool SitesViewModel::coordinatorMode() const { return m_coordinators->isCoordinatorMode(); }

bool SitesViewModel::canAddSite() const {
    // Direct mode holds any number of sites, each with its own sign-in.
    return !coordinatorMode() || !coordinatorUrl().isEmpty();
}

QString SitesViewModel::coordinatorUrl() const {
    // The first signed-in Coordinator: the one Coordinator mode keeps.
    const QStringList urls = m_coordinators->urls();
    for (const QString& url : urls)
        if (m_coordinators->hasSession(url))
            return url;
    return {};
}

QString SitesViewModel::proSiteName() const {
    const int row = m_sites->siteIndexById(m_proSiteId);
    if (row < 0)
        return {};
    return m_sites->data(m_sites->index(row), SiteManager::SiteNameRole).toString();
}

QString SitesViewModel::proSiteText() const {
    if (m_proSiteId.isEmpty())
        return {};
    return tr("The Coordinator keeps %1 but doesn't open it on Reeframe Community, which "
              "covers the sites registered first. It opens again with Reeframe Pro, or when "
              "another site is removed. Nothing has been deleted.")
        .arg(proSiteName());
}

void SitesViewModel::openSite(const QString& siteId) {
    if (m_sites->siteProRequired(siteId)) {
        if (m_proSiteId != siteId) {
            m_proSiteId = siteId;
            emit proSiteChanged();
        }
        return;
    }
    closeProSite();
    const int row = m_sites->siteIndexById(siteId);
    if (row >= 0)
        m_sites->setActiveSiteIndex(row);
}

void SitesViewModel::closeProSite() {
    if (m_proSiteId.isEmpty())
        return;
    m_proSiteId.clear();
    emit proSiteChanged();
}

void SitesViewModel::checkProSite() {
    // The list was reloaded: the site may be gone or open again.
    if (!m_proSiteId.isEmpty() && !m_sites->siteProRequired(m_proSiteId))
        closeProSite();
    else if (!m_proSiteId.isEmpty())
        emit proSiteChanged();
}

void SitesViewModel::beginRegistration() {
    dismissRegisterNotice();
    if (!m_registerOpen) {
        m_registerOpen = true;
        emit registerChanged();
    }
}

void SitesViewModel::closeRegistration() {
    dismissRegisterNotice();
    if (m_registerOpen) {
        m_registerOpen = false;
        emit registerChanged();
    }
}

void SitesViewModel::registerSite(const QString& name, const QString& url) {
    if (m_registering)
        return;
    const QString trimmedName = name.trimmed();
    const QString trimmedUrl = url.trimmed();
    if (trimmedName.isEmpty() || trimmedUrl.isEmpty()) {
        showNotice(tr("Enter a name and an address for the site."), false);
        return;
    }
    CoordinatorClient* client = m_coordinators->clientFor(coordinatorUrl());
    if (!client) {
        showNotice(tr("Sign in to the Coordinator first."), false);
        return;
    }
    dismissRegisterNotice();
    setRegistering(true);
    const QJsonObject body{{QStringLiteral("name"), trimmedName},
                           {QStringLiteral("be_url"), trimmedUrl}};
    client->post(QStringLiteral("/sites"), QJsonDocument(body), this,
                 [this, trimmedName](QRestReply& reply) {
                     setRegistering(false);
                     if (!reply.isSuccess()) {
                         const ApiError error = ApiError::fromReply(reply);
                         showNotice(error.text(), error.isProRequired(), error.learnMoreUrl);
                         return;
                     }
                     closeRegistration();
                     emit siteRegistered(trimmedName);
                     m_sites->refreshCoordinatorSites();
                 });
}

void SitesViewModel::dismissRegisterNotice() {
    if (m_noticeText.isEmpty())
        return;
    m_noticeText.clear();
    m_noticeLink.clear();
    m_noticePro = false;
    emit registerChanged();
}

QString SitesViewModel::learnMoreUrl() const {
    return m_noticeLink.isEmpty() ? ApiError::productPageUrl() : m_noticeLink;
}

void SitesViewModel::learnMore() { QDesktopServices::openUrl(QUrl(learnMoreUrl())); }

void SitesViewModel::showNotice(const QString& text, bool pro, const QString& link) {
    m_noticeText = text;
    m_noticePro = pro;
    m_noticeLink = link;
    emit registerChanged();
}

void SitesViewModel::setRegistering(bool registering) {
    if (m_registering == registering)
        return;
    m_registering = registering;
    emit registerChanged();
}
