// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "StatusInfoViewModel.h"
#include "ExportJobs.h"

#include "SiteFacts.h"
#include "LayoutSitesViewModel.h"
#include "ShellViewModel.h"

#include "BackendClient.h"
#include "CameraModel.h"
#include "ExportModel.h"
#include "SiteManager.h"
#include "VideoSinkRegistry.h"

#include <QDateTime>
#include <QLocale>

StatusInfoViewModel::StatusInfoViewModel(SiteManager* sites, CameraModel* cameras,
                                         VideoSinkRegistry* sinks, ExportModel* exports,
                                         QObject* parent)
    : QObject(parent), m_sites(sites), m_cameras(cameras), m_sinks(sinks), m_exports(exports) {
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, &StatusInfoViewModel::siteChanged);
    if (m_cameras) {
        connect(m_cameras, &QAbstractItemModel::modelReset, this, &StatusInfoViewModel::countCameras);
        connect(m_cameras, &QAbstractItemModel::rowsInserted, this, &StatusInfoViewModel::countCameras);
        connect(m_cameras, &QAbstractItemModel::rowsRemoved, this, &StatusInfoViewModel::countCameras);
        connect(m_cameras, &QAbstractItemModel::dataChanged, this, &StatusInfoViewModel::countCameras);
    }
    if (m_sinks)
        connect(m_sinks, &VideoSinkRegistry::countChanged, this, &StatusInfoViewModel::streamsChanged);
    if (m_exports)
        connect(m_exports, &ExportModel::statusChanged, this, &StatusInfoViewModel::exportChanged);

    m_clock.setSingleShot(true);
    connect(&m_clock, &QTimer::timeout, this, [this] {
        emit clockChanged();
        scheduleClock();
    });
    scheduleClock();
    countCameras();
}

void StatusInfoViewModel::scheduleClock() {
    // The clock shows minutes, so it wakes once a minute, on the minute.
    const QTime now = QTime::currentTime();
    m_clock.start((60 - now.second()) * 1000 - now.msec() + 50);
}

void StatusInfoViewModel::countCameras() {
    int enabled = 0;
    int recording = 0;
    if (m_cameras) {
        for (int row = 0; row < m_cameras->rowCount(); ++row) {
            const QModelIndex i = m_cameras->index(row, 0);
            if (!i.data(CameraModel::CameraEnabledRole).toBool())
                continue;
            ++enabled;
            if (i.data(CameraModel::CameraRecordingRole).toBool())
                ++recording;
        }
    }
    if (enabled == m_enabled && recording == m_recording)
        return;
    m_enabled = enabled;
    m_recording = recording;
    emit camerasChanged();
}

void StatusInfoViewModel::setLayoutSites(LayoutSitesViewModel* layoutSites,
                                         ShellViewModel* shell) {
    m_layoutSites = layoutSites;
    m_shell = shell;
    const auto changed = [this] {
        emit siteChanged();
        emit camerasChanged();
        emit diskChanged();
    };
    if (layoutSites)
        connect(layoutSites, &LayoutSitesViewModel::summaryChanged, this, changed);
    if (shell)
        connect(shell, &ShellViewModel::currentAreaChanged, this, changed);
    changed();
}

void StatusInfoViewModel::setSiteFacts(SiteFacts* facts) {
    m_facts = facts;
    if (facts)
        connect(facts, &SiteFacts::factsChanged, this, &StatusInfoViewModel::diskChanged);
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, &StatusInfoViewModel::diskChanged);
    emit diskChanged();
}

QString StatusInfoViewModel::formatBytes(qint64 bytes) {
    static const char* const units[] = {"B", "KB", "MB", "GB", "TB", "PB"};
    double value = double(qMax<qint64>(bytes, 0));
    int unit = 0;
    while (value >= 1000.0 && unit < 5) {
        value /= 1000.0;
        ++unit;
    }
    return QLocale().toString(value, 'f', value < 10.0 && unit > 0 ? 1 : 0) + QLatin1Char(' ') +
           QLatin1String(units[unit]);
}

QString StatusInfoViewModel::diskSite() const {
    if (!m_facts || !m_sites)
        return {};
    const QStringList sites =
        layoutScope() ? m_layoutSites->layoutSites() : QStringList{m_sites->activeSiteId()};
    QString least;
    for (const QString& site : sites) {
        const qint64 free = m_facts->freeBytes(site);
        if (free >= 0 && (least.isEmpty() || free < m_facts->freeBytes(least)))
            least = site;
    }
    return least;
}

QString StatusInfoViewModel::diskText() const {
    const QString site = diskSite();
    if (site.isEmpty())
        return {};
    const QString free = formatBytes(m_facts->freeBytes(site));
    return layoutScope() ? tr("%1 %2 free").arg(m_sites->siteName(site), free)
                         : tr("%1 free").arg(free);
}

QString StatusInfoViewModel::diskState() const {
    const QString site = diskSite();
    const qint64 total = site.isEmpty() ? -1 : m_facts->totalBytes(site);
    if (total <= 0)
        return QStringLiteral("ok");
    const double share = double(m_facts->freeBytes(site)) / double(total);
    return share < 0.05 ? QStringLiteral("danger")
         : share < 0.15 ? QStringLiteral("warning")
                        : QStringLiteral("ok");
}

bool StatusInfoViewModel::layoutScope() const {
    return m_layoutSites && m_layoutSites->mixed() && m_shell &&
           m_shell->currentArea() == QLatin1String("live");
}

QString StatusInfoViewModel::siteIcon() const {
    return layoutScope() ? QStringLiteral("world") : QStringLiteral("wifi");
}

QString StatusInfoViewModel::siteCommand() const {
    return layoutScope() ? QStringLiteral("layout.sites") : QStringLiteral("area.sites");
}

QString StatusInfoViewModel::siteText() const {
    if (layoutScope())
        return m_layoutSites->summaryText();
    if (!m_sites || m_sites->activeSiteId().isEmpty())
        return tr("Not connected to a site");
    const QString name = m_sites->activeSiteName();
    switch (BackendClient::Status(m_sites->activeSiteStatus())) {
    case BackendClient::Status::Online:
        return m_sites->activeSiteCoordinatorUrl().isEmpty() ? tr("%1 · direct").arg(name)
                                                             : tr("%1 · via Coordinator").arg(name);
    case BackendClient::Status::Connecting:
        return tr("%1 · connecting").arg(name);
    case BackendClient::Status::Error:
        return tr("%1 · unreachable").arg(name);
    case BackendClient::Status::Disconnected:
        break;
    }
    return tr("%1 · offline").arg(name);
}

QString StatusInfoViewModel::siteState() const {
    if (layoutScope())
        return m_layoutSites->attention() ? QStringLiteral("warning") : QStringLiteral("ok");
    if (!m_sites || m_sites->activeSiteId().isEmpty())
        return QStringLiteral("warning");
    switch (BackendClient::Status(m_sites->activeSiteStatus())) {
    case BackendClient::Status::Online:
        return QStringLiteral("ok");
    case BackendClient::Status::Connecting:
        return QStringLiteral("warning");
    default:
        return QStringLiteral("danger");
    }
}

QString StatusInfoViewModel::recordingText() const {
    // With a mixed layout, the cameras of its other sites count too, and
    // sites that can't tell (signed out, offline) are named as unknown.
    LayoutSitesViewModel::Recording other;
    if (layoutScope())
        other = m_layoutSites->otherSitesRecording();
    const int enabled = m_enabled + other.enabled;
    const int missing = enabled - m_recording - other.recording;
    QString text;
    if (enabled == 0)
        text = tr("No cameras");
    else if (missing == 0)
        text = enabled == 1 ? tr("The camera is recording")
                            : tr("All %1 cameras recording").arg(enabled);
    else
        text = missing == 1 ? tr("1 camera not recording")
                            : tr("%1 cameras not recording").arg(missing);
    if (other.unknownSites > 0)
        text += QStringLiteral(" · ") + (other.unknownSites == 1
                                             ? tr("1 site unknown")
                                             : tr("%1 sites unknown").arg(other.unknownSites));
    return text;
}

QString StatusInfoViewModel::recordingState() const {
    LayoutSitesViewModel::Recording other;
    if (layoutScope())
        other = m_layoutSites->otherSitesRecording();
    const int enabled = m_enabled + other.enabled;
    if (enabled == 0)
        return other.unknownSites > 0 ? QStringLiteral("warning") : QString();
    if (m_recording + other.recording != enabled)
        return QStringLiteral("danger");
    return other.unknownSites > 0 ? QStringLiteral("warning") : QStringLiteral("ok");
}

QString StatusInfoViewModel::streamsText() const {
    return tr("%1 / %2 streams").arg(m_sinks ? m_sinks->count() : 0).arg(kMaxStreams);
}

void StatusInfoViewModel::setJobs(ExportJobs* jobs) {
    m_jobs = jobs;
    if (m_jobs)
        connect(m_jobs, &ExportJobs::summaryChanged, this, &StatusInfoViewModel::exportChanged);
    emit exportChanged();
}

static bool panelExportRunning(const ExportModel* exports) {
    if (!exports)
        return false;
    const QString s = exports->status();
    return !s.isEmpty() && s != QLatin1String("completed") && s != QLatin1String("failed");
}

bool StatusInfoViewModel::exportRunning() const {
    return panelExportRunning(m_exports) || (m_jobs && m_jobs->rowCount() > 0);
}

QString StatusInfoViewModel::exportText() const {
    if (m_jobs && m_jobs->rowCount() > 0)
        return m_jobs->statusText();
    return panelExportRunning(m_exports) ? tr("Export running") : QString();
}

QString StatusInfoViewModel::exportCommand() const {
    return m_jobs && m_jobs->rowCount() > 0 ? QStringLiteral("jobs.open") : QStringLiteral("area.live");
}

QString StatusInfoViewModel::clockText() const {
    return QLocale().toString(QTime::currentTime(), QLocale::ShortFormat);
}
