// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "StatusInfoViewModel.h"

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

QString StatusInfoViewModel::siteText() const {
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
    if (m_enabled == 0)
        return tr("No cameras");
    const int missing = m_enabled - m_recording;
    if (missing == 0)
        return m_enabled == 1 ? tr("The camera is recording")
                              : tr("All %1 cameras recording").arg(m_enabled);
    return missing == 1 ? tr("1 camera not recording") : tr("%1 cameras not recording").arg(missing);
}

QString StatusInfoViewModel::recordingState() const {
    if (m_enabled == 0)
        return {};
    return m_recording == m_enabled ? QStringLiteral("ok") : QStringLiteral("danger");
}

QString StatusInfoViewModel::streamsText() const {
    return tr("%1 / %2 streams").arg(m_sinks ? m_sinks->count() : 0).arg(kMaxStreams);
}

bool StatusInfoViewModel::exportRunning() const {
    if (!m_exports)
        return false;
    const QString s = m_exports->status();
    return !s.isEmpty() && s != QLatin1String("completed") && s != QLatin1String("failed");
}

QString StatusInfoViewModel::exportText() const {
    return exportRunning() ? tr("Export running") : QString();
}

QString StatusInfoViewModel::clockText() const {
    return QLocale().toString(QTime::currentTime(), QLocale::ShortFormat);
}
