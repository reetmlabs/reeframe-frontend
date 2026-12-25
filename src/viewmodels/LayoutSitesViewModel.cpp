// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LayoutSitesViewModel.h"

#include "SiteFacts.h"

#include "BackendClient.h"
#include "CommandRegistry.h"
#include "CoordinatorClient.h"
#include "CoordinatorManager.h"
#include "SiteCameraDirectory.h"
#include "SiteManager.h"
#include "TileLayoutModel.h"

LayoutSitesViewModel::LayoutSitesViewModel(TileLayoutModel* layout, SiteManager* sites,
                                           SiteCameraDirectory* siteCameras,
                                           CoordinatorManager* coordinators,
                                           CommandRegistry* commands, QObject* parent)
    : QAbstractListModel(parent), m_layout(layout), m_sites(sites), m_siteCameras(siteCameras),
      m_coordinators(coordinators) {
    connect(layout, &TileLayoutModel::layoutChanged, this, &LayoutSitesViewModel::rebuild);
    connect(layout, &TileLayoutModel::activeSiteChanged, this, &LayoutSitesViewModel::rebuild);
    connect(sites, &SiteManager::countChanged, this, &LayoutSitesViewModel::rebuild);
    connect(sites, &SiteManager::activeSiteChanged, this, &LayoutSitesViewModel::rebuild);
    connect(sites, &QAbstractItemModel::modelReset, this, &LayoutSitesViewModel::rebuild);
    connect(sites, &QAbstractItemModel::dataChanged, this, &LayoutSitesViewModel::refreshStates);
    if (siteCameras) {
        connect(siteCameras, &QAbstractItemModel::modelReset, this,
                &LayoutSitesViewModel::refreshStates);
        connect(siteCameras, &QAbstractItemModel::dataChanged, this,
                &LayoutSitesViewModel::refreshStates);
    }
    if (coordinators) {
        connect(coordinators, &CoordinatorManager::sessionsChanged, this, [this] {
            disconnect(m_coordinatorFailure);
            m_busy.clear();
            rebuild();
        });
        connect(coordinators, &CoordinatorManager::modeChanged, this,
                &LayoutSitesViewModel::rebuild);
    }
    if (commands)
        connect(commands, &CommandRegistry::triggered, this, [this](const QString& id) {
            if (id == QLatin1String("layout.sites"))
                openPopup();
        });
    rebuild();
}

int LayoutSitesViewModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant LayoutSitesViewModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const QString& siteId = m_rows.at(index.row());
    const QString state = siteState(siteId);
    BackendClient* client = m_sites ? m_sites->clientForSite(siteId) : nullptr;
    switch (role) {
    case SiteIdRole:
        return siteId;
    case SiteNameRole: {
        const QString name = m_sites ? m_sites->siteName(siteId) : QString();
        return name.isEmpty() ? tr("Removed site") : name;
    }
    case SiteStateRole:
        return state;
    case SiteStateTextRole:
        if (state == QLatin1String("ready") && client && !client->username().isEmpty())
            return tr("Signed in as %1").arg(client->username());
        return stateText(siteId, state);
    case SiteTilesTextRole: {
        const int n = tileCount(siteId);
        return n == 0 ? tr("Not in this layout") : n == 1 ? tr("1 tile") : tr("%1 tiles").arg(n);
    }
    case SitePathRole:
        return coordinatorMode() ? tr("Through Coordinator") : tr("Direct");
    case SiteSignedInRole:
        return client && client->hasSession() && !client->username().isEmpty()
                   ? tr("Signed in as %1").arg(client->username())
                   : QString();
    case SiteActiveRole:
        return m_sites && siteId == m_sites->activeSiteId();
    case SiteCanSignInRole:
        return state == QLatin1String("signedOut");
    case SiteCanRetryRole:
        return state == QLatin1String("offline");
    case SiteBusyRole:
        return m_busy.value(siteId);
    case SiteErrorRole:
        return m_errors.value(siteId);
    case SiteTitleRole: {
        const QString name = data(index, SiteNameRole).toString();
        return data(index, SiteActiveRole).toBool() ? tr("%1 · active site").arg(name) : name;
    }
    case SiteDetailsRole: {
        QStringList parts{data(index, SiteTilesTextRole).toString(),
                          data(index, SitePathRole).toString()};
        const QString signedIn = data(index, SiteSignedInRole).toString();
        if (!signedIn.isEmpty())
            parts << signedIn;
        return parts.join(QStringLiteral(" · "));
    }
    case SiteIconRole:
        return state == QLatin1String("ready")       ? QStringLiteral("circle-check")
               : state == QLatin1String("signedOut") ? QStringLiteral("lock")
               : state == QLatin1String("proRequired") ? QStringLiteral("crown")
               : state == QLatin1String("removed")   ? QStringLiteral("x")
                                                     : QStringLiteral("alert-triangle");
    case SiteToneRole:
        return state == QLatin1String("ready")       ? QStringLiteral("ok")
               : state == QLatin1String("offline")   ? QStringLiteral("danger")
                                                     : QStringLiteral("warning");
    case SiteCodeRole:
        return m_facts ? m_facts->shortCode(siteId) : QString();
    case SiteColorRole:
        return m_facts ? m_facts->color(siteId) : QColor();
    default:
        return {};
    }
}

QHash<int, QByteArray> LayoutSitesViewModel::roleNames() const {
    return {{SiteIdRole, "siteId"},           {SiteNameRole, "siteName"},
            {SiteStateRole, "siteState"},     {SiteStateTextRole, "siteStateText"},
            {SiteTilesTextRole, "siteTilesText"}, {SitePathRole, "sitePath"},
            {SiteSignedInRole, "siteSignedIn"}, {SiteActiveRole, "siteActive"},
            {SiteCanSignInRole, "siteCanSignIn"}, {SiteCanRetryRole, "siteCanRetry"},
            {SiteBusyRole, "siteBusy"},       {SiteErrorRole, "siteError"},
            {SiteIconRole, "siteIcon"},       {SiteToneRole, "siteTone"},
            {SiteTitleRole, "siteTitle"},     {SiteDetailsRole, "siteDetails"},
            {SiteCodeRole, "siteCode"},       {SiteColorRole, "siteColor"}};
}

bool LayoutSitesViewModel::mixed() const { return m_layout && m_layout->siteIds().size() > 1; }

bool LayoutSitesViewModel::coordinatorMode() const {
    return m_coordinators && m_coordinators->isCoordinatorMode();
}

QString LayoutSitesViewModel::siteState(const QString& siteId) const {
    if (!m_sites || m_sites->siteIndexById(siteId) < 0)
        return QStringLiteral("removed");
    if (m_sites->siteProRequired(siteId))
        return QStringLiteral("proRequired");
    BackendClient* client = m_sites->clientForSite(siteId);
    if (!client || client->status() == BackendClient::Status::Error)
        return QStringLiteral("offline");
    if (!client->hasSession() || client->tokenRejected())
        return QStringLiteral("signedOut");
    return QStringLiteral("ready");
}

QString LayoutSitesViewModel::stateText(const QString& siteId, const QString& state) const {
    const QString name = m_sites ? m_sites->siteName(siteId) : QString();
    if (state == QLatin1String("signedOut"))
        return coordinatorMode() ? tr("Sign in to the Coordinator") : tr("Sign in to %1").arg(name);
    if (state == QLatin1String("offline"))
        return tr("%1 is offline").arg(name);
    if (state == QLatin1String("proRequired"))
        return tr("Pro feature");
    if (state == QLatin1String("removed"))
        return tr("Site removed from this app");
    return tr("Showing video");
}

int LayoutSitesViewModel::signInCount() const {
    int n = 0;
    for (const QString& siteId : m_rows)
        if (siteId != m_extraSite && siteState(siteId) == QLatin1String("signedOut"))
            ++n;
    return n;
}

bool LayoutSitesViewModel::attention() const {
    if (!mixed())
        return false;
    for (const QString& siteId : m_rows)
        if (siteId != m_extraSite && siteState(siteId) != QLatin1String("ready"))
            return true;
    return false;
}

QString LayoutSitesViewModel::summaryText() const {
    if (!mixed())
        return {};
    int offline = 0;
    int other = 0;
    const QStringList layoutSites = m_layout->siteIds();
    for (const QString& siteId : layoutSites) {
        const QString state = siteState(siteId);
        if (state == QLatin1String("offline"))
            ++offline;
        else if (state != QLatin1String("ready") && state != QLatin1String("signedOut"))
            ++other;
    }
    QStringList parts{tr("%1 sites in this layout").arg(layoutSites.size())};
    if (const int n = signInCount())
        parts << (n == 1 ? tr("1 needs sign-in") : tr("%1 need sign-in").arg(n));
    if (offline)
        parts << tr("%1 offline").arg(offline);
    if (other)
        parts << (other == 1 ? tr("1 can't show video") : tr("%1 can't show video").arg(other));
    return parts.join(QStringLiteral(" · "));
}

LayoutSitesViewModel::Recording LayoutSitesViewModel::otherSitesRecording() const {
    Recording r;
    if (!mixed() || !m_sites)
        return r;
    const QStringList layoutSites = m_layout->siteIds();
    for (const QString& siteId : layoutSites) {
        if (siteId == m_sites->activeSiteId())
            continue;
        if (!m_siteCameras || !m_siteCameras->recordingCounts(siteId, &r.enabled, &r.recording))
            ++r.unknownSites;
    }
    return r;
}

QStringList LayoutSitesViewModel::troubledSites() const {
    QStringList out;
    if (!mixed())
        return out;
    for (const QString& siteId : m_rows)
        if (siteId != m_extraSite && siteState(siteId) != QLatin1String("ready"))
            out << siteId;
    return out;
}

QVariantList LayoutSitesViewModel::banners() const {
    QVariantList out;
    const QStringList troubled = troubledSites();
    for (const QString& siteId : troubled.mid(0, kMaxBanners)) {
        const QString state = siteState(siteId);
        const QString name = m_sites ? m_sites->siteName(siteId) : QString();
        const int n = tileCount(siteId);
        const QString tiles = n == 1 ? tr("1 tile in this layout") : tr("%1 tiles in this layout").arg(n);
        QVariantMap banner{{QStringLiteral("siteId"), siteId}};
        QString text;
        QString action;
        QString actionText;
        if (state == QLatin1String("signedOut")) {
            text = coordinatorMode() ? tr("Sign in to the Coordinator to see %1").arg(name)
                                     : tr("%1 needs sign-in").arg(name);
            action = QStringLiteral("signIn");
            actionText = tr("Sign in");
        } else if (state == QLatin1String("offline")) {
            const QDateTime since = m_offlineSince.value(siteId);
            text = since.isValid()
                       ? tr("%1 is offline since %2").arg(name, since.toString(QStringLiteral("HH:mm")))
                       : tr("%1 is offline").arg(name);
            action = QStringLiteral("retry");
            actionText = tr("Retry now");
        } else {
            text = stateText(siteId, state);
        }
        QString full = text + QStringLiteral(" · ") + tiles;
        if (state == QLatin1String("offline"))
            full += QStringLiteral(" · ") + tr("retrying");
        // Same icon and tone as the site's row.
        const int row = m_rows.indexOf(siteId);
        banner.insert(QStringLiteral("icon"), data(index(row), SiteIconRole));
        banner.insert(QStringLiteral("tone"), data(index(row), SiteToneRole));
        banner.insert(QStringLiteral("text"), full);
        banner.insert(QStringLiteral("action"), action);
        banner.insert(QStringLiteral("actionText"), actionText);
        out << banner;
    }
    return out;
}

QString LayoutSitesViewModel::moreText() const {
    const int more = int(troubledSites().size()) - kMaxBanners;
    return more > 0 ? tr("+%1 more").arg(more) : QString();
}

void LayoutSitesViewModel::setSiteFacts(SiteFacts* facts) {
    m_facts = facts;
    if (facts)
        connect(facts, &SiteFacts::badgesChanged, this, [this] {
            if (rowCount() > 0)
                emit dataChanged(index(0), index(rowCount() - 1), {SiteCodeRole, SiteColorRole});
        });
}

QStringList LayoutSitesViewModel::layoutSites() const {
    QStringList ids = listedSites();
    if (!m_extraSite.isEmpty() && !(m_layout && m_layout->siteIds().contains(m_extraSite)))
        ids.removeAll(m_extraSite);
    return ids;
}

QStringList LayoutSitesViewModel::listedSites() const {
    QStringList ids = m_layout ? m_layout->siteIds() : QStringList();
    // The active site first, as in the camera tree.
    const QString active = m_sites ? m_sites->activeSiteId() : QString();
    if (ids.removeAll(active) > 0)
        ids.prepend(active);
    if (!m_extraSite.isEmpty() && !ids.contains(m_extraSite))
        ids.append(m_extraSite);
    return ids;
}

int LayoutSitesViewModel::tileCount(const QString& siteId) const {
    if (!m_layout)
        return 0;
    int n = 0;
    for (int row = 0; row < m_layout->rowCount(); ++row) {
        const QModelIndex idx = m_layout->index(row, 0);
        if (!idx.data(TileLayoutModel::TileCameraIdRole).toString().isEmpty() &&
            idx.data(TileLayoutModel::TileSiteIdRole).toString() == siteId)
            ++n;
    }
    return n;
}

void LayoutSitesViewModel::rebuild() {
    const QStringList next = listedSites();
    if (next != m_rows) {
        beginResetModel();
        m_rows = next;
        endResetModel();
    }
    watchClients();
    refreshStates();
}

void LayoutSitesViewModel::watchClients() {
    for (const auto& c : std::as_const(m_clientConnections))
        disconnect(c);
    m_clientConnections.clear();
    if (!m_sites)
        return;
    for (const QString& siteId : std::as_const(m_rows)) {
        BackendClient* client = m_sites->clientForSite(siteId);
        if (!client)
            continue;
        m_clientConnections << connect(client, &BackendClient::sessionChanged, this,
                                       [this, siteId] {
                                           if (m_busy.value(siteId))
                                               setBusy(siteId, false);
                                           refreshStates();
                                       })
                            << connect(client, &BackendClient::statusChanged, this,
                                       &LayoutSitesViewModel::refreshStates)
                            << connect(client, &BackendClient::tokenRejectedChanged, this,
                                       &LayoutSitesViewModel::refreshStates)
                            << connect(client, &BackendClient::signInFailed, this,
                                       [this, siteId](const QString& message) {
                                           setBusy(siteId, false, message);
                                       });
    }
}

void LayoutSitesViewModel::refreshStates() {
    for (const QString& siteId : std::as_const(m_rows)) {
        if (siteState(siteId) == QLatin1String("offline")) {
            if (!m_offlineSince.contains(siteId))
                m_offlineSince.insert(siteId, QDateTime::currentDateTime());
        } else {
            m_offlineSince.remove(siteId);
        }
    }
    if (!m_rows.isEmpty())
        emit dataChanged(index(0), index(m_rows.size() - 1));
    emit summaryChanged();
    // Everyone listed is signed in: nothing left to ask.
    if (m_signInOpen) {
        bool waiting = false;
        for (const QString& siteId : std::as_const(m_rows))
            waiting = waiting || siteState(siteId) == QLatin1String("signedOut");
        if (!waiting)
            closeSignIn();
    }
}

void LayoutSitesViewModel::setBusy(const QString& siteId, bool busy, const QString& error) {
    m_busy[siteId] = busy;
    m_errors[siteId] = error;
    const int row = m_rows.indexOf(siteId);
    if (row >= 0)
        emit dataChanged(index(row), index(row), {SiteBusyRole, SiteErrorRole});
}

void LayoutSitesViewModel::openPopup() {
    if (m_popupOpen)
        return;
    m_popupOpen = true;
    emit popupChanged();
}

void LayoutSitesViewModel::closePopup() {
    if (!m_popupOpen)
        return;
    m_popupOpen = false;
    emit popupChanged();
}

void LayoutSitesViewModel::openSignIn(const QString& siteId) {
    m_extraSite = siteId;
    m_errors.clear();
    rebuild();
    m_popupOpen = false;
    m_signInOpen = true;
    emit popupChanged();
    emit signInChanged();
}

void LayoutSitesViewModel::closeSignIn() {
    if (!m_signInOpen)
        return;
    m_signInOpen = false;
    m_busy.clear();
    m_errors.clear();
    emit signInChanged();
    if (!m_extraSite.isEmpty()) {
        m_extraSite.clear();
        rebuild();
    }
}

void LayoutSitesViewModel::signIn(const QString& siteId, const QString& username,
                                  const QString& password) {
    if (username.isEmpty() || password.isEmpty()) {
        setBusy(siteId, false, tr("Enter a username and password."));
        return;
    }
    if (coordinatorMode()) {
        // One sign-in to the Coordinator covers every site of the layout.
        CoordinatorClient* client = m_coordinators->client();
        if (!client)
            return;
        setBusy(siteId, true);
        disconnect(m_coordinatorFailure);
        m_coordinatorFailure = connect(
            client, &CoordinatorClient::signInFailed, this,
            [this, siteId](const QString& message) { setBusy(siteId, false, message); },
            Qt::SingleShotConnection);
        client->signIn(username, password);
        return;
    }
    BackendClient* client = m_sites ? m_sites->clientForSite(siteId) : nullptr;
    if (!client) {
        setBusy(siteId, false, tr("This site can't be reached."));
        return;
    }
    setBusy(siteId, true);
    client->signIn(username, password);
}

void LayoutSitesViewModel::runBannerAction(const QString& siteId) {
    const QString state = siteState(siteId);
    if (state == QLatin1String("signedOut"))
        openSignIn();
    else if (state == QLatin1String("offline"))
        retry(siteId);
}

void LayoutSitesViewModel::retry(const QString& siteId) {
    if (!m_sites)
        return;
    m_sites->checkHealth(siteId);
    if (m_siteCameras)
        m_siteCameras->refresh();
}
