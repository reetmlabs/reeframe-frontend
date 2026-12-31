// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "MatrixViewModel.h"

#include "LiveTiming.h"
#include "CameraKey.h"

#include <utility>
#include "CameraModel.h"
#include "MultiSiteViewModel.h"
#include "SiteCameraDirectory.h"
#include "TileLayoutModel.h"

#include <QScopedValueRollback>
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace {

const QList<int> kCameraRoles = {MatrixViewModel::HasCameraRole,
                                 MatrixViewModel::CameraNameRole,
                                 MatrixViewModel::CameraLocationRole,
                                 MatrixViewModel::CameraRecordingRole,
                                 MatrixViewModel::RestreamUrlRole,
                                 MatrixViewModel::AwaitingRestreamRole,
                                 MatrixViewModel::OtherSiteRole,
                                 MatrixViewModel::SiteNameRole,
                                 MatrixViewModel::CameraKeyRole,
                                 MatrixViewModel::SiteSignedOutRole,
                                 MatrixViewModel::SiteCodeRole,
                                 MatrixViewModel::SiteColorRole,
                                 MatrixViewModel::ShowSiteBadgeRole,
                                 MatrixViewModel::TimeZoneRole,
                                 MatrixViewModel::AccessibleNameRole};

} // namespace

MatrixViewModel::MatrixViewModel(QObject* parent) : QIdentityProxyModel(parent) {}

void MatrixViewModel::setTileLayout(TileLayoutModel* tileLayout) {
    if (m_tileLayout == tileLayout)
        return;
    if (m_tileLayout)
        disconnect(m_tileLayout, nullptr, this, nullptr);
    m_tileLayout = tileLayout;
    setSourceModel(tileLayout);
    if (tileLayout) {
        connect(tileLayout, &QAbstractItemModel::rowsInserted, this,
                [this](const QModelIndex&, int first, int last) {
                    requestStreamsForRows(first, last);
                });
        connect(tileLayout, &QAbstractItemModel::modelReset, this,
                [this] { requestStreamsForRows(0, rowCount() - 1); });
        connect(tileLayout, &QAbstractItemModel::dataChanged, this,
                &MatrixViewModel::onTilesChanged);
        // Badges show only while the layout mixes sites.
        connect(tileLayout, &TileLayoutModel::layoutChanged, this, [this] {
            const bool mixed = m_tileLayout->siteIds().size() > 1;
            if (mixed != std::exchange(m_mixed, mixed))
                emitSiteStates();
        });
        m_mixed = tileLayout->siteIds().size() > 1;
        requestStreamsForRows(0, rowCount() - 1);
    }
    emit tileLayoutChanged();
}

void MatrixViewModel::setCameras(CameraModel* cameras) {
    if (m_cameras == cameras)
        return;
    for (const auto& connection : std::as_const(m_cameraConnections))
        disconnect(connection);
    m_cameraConnections.clear();
    m_cameras = cameras;
    if (cameras) {
        m_cameraConnections = {
            // Another site's camera (a key with a site) is handled from
            // SiteCameraDirectory's own signals below.
            connect(cameras, &CameraModel::restreamStateChanged, this,
                    [this](const QString& cameraId, const QString&, bool sub) {
                        if (CameraKey::split(cameraId).siteId.isEmpty())
                            onRestreamStateChanged(cameraId, sub);
                    }),
            connect(cameras, &CameraModel::restreamStartFailed, this,
                    [this](const QString& cameraId, bool sub) {
                        if (CameraKey::split(cameraId).siteId.isEmpty())
                            onRestreamStartFailed(cameraId, sub);
                    }),
            connect(cameras, &CameraModel::recordingStateChanged, this,
                    [this](const QString& cameraId, bool) {
                        if (CameraKey::split(cameraId).siteId.isEmpty())
                            emitCameraRows(cameraId, {CameraRecordingRole});
                    }),
            connect(cameras, &QAbstractItemModel::modelReset, this,
                    &MatrixViewModel::onCamerasReset),
            connect(cameras, &CameraModel::backendRecovered, this,
                    &MatrixViewModel::onBackendRecovered),
        };
        onCamerasReset();
    }
    emit camerasChanged();
}

void MatrixViewModel::setSiteCameras(SiteCameraDirectory* siteCameras) {
    if (m_siteCameras == siteCameras)
        return;
    for (const auto& connection : std::as_const(m_siteCameraConnections))
        disconnect(connection);
    m_siteCameraConnections.clear();
    m_siteCameras = siteCameras;
    if (siteCameras) {
        m_siteCameraConnections = {
            connect(siteCameras, &SiteCameraDirectory::restreamStateChanged, this,
                    [this](const QString& siteId, const QString& cameraId, const QString&,
                           bool sub) { onRestreamStateChanged(keyFor(siteId, cameraId), sub); }),
            connect(siteCameras, &SiteCameraDirectory::restreamStartFailed, this,
                    [this](const QString& siteId, const QString& cameraId, bool sub) {
                        onRestreamStartFailed(keyFor(siteId, cameraId), sub);
                    }),
            connect(siteCameras, &SiteCameraDirectory::recordingStateChanged, this,
                    [this](const QString& siteId, const QString& cameraId, bool) {
                        emitCameraRows(keyFor(siteId, cameraId), {CameraRecordingRole});
                    }),
            // A site's state (signed out, offline) changes its tiles.
            connect(siteCameras, &QAbstractItemModel::dataChanged, this,
                    &MatrixViewModel::emitSiteStates),
            connect(siteCameras, &QAbstractItemModel::modelReset, this,
                    &MatrixViewModel::emitSiteStates),
            connect(siteCameras, &SiteCameraDirectory::camerasChanged, this,
                    &MatrixViewModel::onSiteCamerasChanged),
            connect(siteCameras, &SiteCameraDirectory::backendRecovered, this,
                    [this](const QString& siteId) {
                        for (int row = 0; row < rowCount(); ++row)
                            if (index(row, 0).data(TileLayoutModel::TileSiteIdRole) == siteId)
                                startStreamOfRow(row);
                    }),
        };
        onCamerasReset();
    }
    emit camerasChanged();
}

QVariant MatrixViewModel::data(const QModelIndex& index, int role) const {
    if (role < HasCameraRole)
        return QIdentityProxyModel::data(index, role);
    const QString cameraId = QIdentityProxyModel::data(index, TileLayoutModel::TileCameraIdRole)
                                 .toString();
    const QString siteId = QIdentityProxyModel::data(index, TileLayoutModel::TileSiteIdRole)
                               .toString();
    const QString key = keyFor(siteId, cameraId);
    switch (role) {
    case HasCameraRole:
        return !cameraId.isEmpty();
    case OtherSiteRole:
        return !cameraId.isEmpty() && isOtherSite(siteId);
    case CameraKeyRole:
        return key;
    case SiteCodeRole:
        return m_siteFacts ? m_siteFacts->shortCode(tileSite(siteId)) : QString();
    case SiteColorRole:
        return m_siteFacts ? m_siteFacts->color(tileSite(siteId)) : QColor();
    case ShowSiteBadgeRole:
        return !cameraId.isEmpty() && m_siteBadgeMode != QLatin1String("never") &&
               (m_siteBadgeMode == QLatin1String("always") ||
                (m_tileLayout && m_tileLayout->siteIds().size() > 1));
    case TimeZoneRole:
        return m_siteFacts ? m_siteFacts->otherTimeZone(tileSite(siteId)) : QString();
    case AccessibleNameRole: {
        const QString camera = data(index, CameraNameRole).toString();
        if (!data(index, ShowSiteBadgeRole).toBool())
            return camera;
        QString site = data(index, SiteNameRole).toString();
        if (site.isEmpty() && m_siteFacts) {
            const QVariantMap badge = m_siteFacts->badges().value(tileSite(siteId)).toMap();
            site = badge.value(QStringLiteral("name")).toString();
            if (site.isEmpty())
                site = badge.value(QStringLiteral("code")).toString();
        }
        return site.isEmpty() ? camera : tr("%1, %2").arg(camera, site);
    }
    case SiteSignedOutRole:
        return !cameraId.isEmpty() && isOtherSite(siteId) && m_siteCameras &&
               m_siteCameras->siteState(siteId) == QLatin1String("signedOut");
    case AwaitingRestreamRole: {
        const auto it = m_retries.constFind(key);
        return it != m_retries.cend() && it->timer && it->timer->isActive();
    }
    case RestreamUrlRole:
        if (cameraId.isEmpty() || m_blankedUrls.contains(key))
            return QString();
        break;
    default:
        break;
    }
    const QVariantMap camera = cameraDataOfRow(index.row());
    switch (role) {
    case CameraNameRole:
        return camera.value(QStringLiteral("cameraName")).toString();
    case CameraLocationRole:
        return camera.value(QStringLiteral("cameraLocation")).toString();
    case CameraRecordingRole:
        return camera.value(QStringLiteral("cameraRecording")).toBool();
    case RestreamUrlRole:
        return camera.value(QStringLiteral("cameraSubRestreamUrl")).toString();
    case SiteNameRole:
        return camera.value(QStringLiteral("siteName")).toString();
    default:
        return {};
    }
}

QHash<int, QByteArray> MatrixViewModel::roleNames() const {
    QHash<int, QByteArray> names = QIdentityProxyModel::roleNames();
    names.insert(HasCameraRole, "tileHasCamera");
    names.insert(CameraNameRole, "tileCameraName");
    names.insert(CameraLocationRole, "tileCameraLocation");
    names.insert(CameraRecordingRole, "tileCameraRecording");
    names.insert(RestreamUrlRole, "tileRestreamUrl");
    names.insert(AwaitingRestreamRole, "tileAwaitingRestream");
    names.insert(OtherSiteRole, "tileOtherSite");
    names.insert(SiteNameRole, "tileSiteName");
    names.insert(CameraKeyRole, "tileCameraKey");
    names.insert(SiteSignedOutRole, "tileSiteSignedOut");
    names.insert(SiteCodeRole, "tileSiteCode");
    names.insert(SiteColorRole, "tileSiteColor");
    names.insert(ShowSiteBadgeRole, "tileShowSiteBadge");
    names.insert(AccessibleNameRole, "tileAccessibleName");
    names.insert(TimeZoneRole, "tileTimeZone");
    return names;
}

bool MatrixViewModel::allowsDrop(const QString& siteId, const QString& replacedTileId) const {
    if (!m_multiSite || !m_tileLayout)
        return true;
    QStringList next;
    for (int row = 0; row < rowCount(); ++row) {
        const QModelIndex idx = index(row, 0);
        if (idx.data(TileLayoutModel::TileIdRole).toString() == replacedTileId ||
            idx.data(TileLayoutModel::TileCameraIdRole).toString().isEmpty())
            continue;
        next.append(idx.data(TileLayoutModel::TileSiteIdRole).toString());
    }
    next.append(siteId);
    return m_multiSite->tryGrid(next);
}

void MatrixViewModel::dropOnGrid(const QString& cameraId, qreal x, qreal y, qreal columnWidth,
                                 qreal rowHeight, const QString& siteId) {
    // A template has a tile in every cell: drops land on tiles.
    if (!m_tileLayout || cameraId.isEmpty() || m_tileLayout->rows() > 0)
        return;
    const QString site = siteId.isEmpty() ? m_tileLayout->activeSiteId() : siteId;
    if (m_tileLayout->hasCameraAssigned(cameraId, site) || !allowsDrop(site, {}))
        return;
    const QString tileId = m_tileLayout->addTile();
    if (tileId.isEmpty())
        return;
    const int columns = m_tileLayout->columns();
    const int col = columnWidth > 0
                        ? std::clamp(int(std::lround(x / columnWidth)), 0, columns - 1)
                        : 0;
    const int row = rowHeight > 0 ? std::max(0, int(std::lround(y / rowHeight))) : 0;
    m_tileLayout->moveTileWithPush(tileId, col, row);
    assignDropped(tileId, cameraId, site);
    LiveTiming::begin(keyFor(site, cameraId), QStringLiteral("drop"));
    startStreamOfRow(rowOf(tileId));
}

void MatrixViewModel::dropOnTile(const QString& tileId, const QString& cameraId,
                                 const QString& siteId) {
    if (!m_tileLayout || cameraId.isEmpty())
        return;
    const QString site = siteId.isEmpty() ? m_tileLayout->activeSiteId() : siteId;
    if (m_tileLayout->hasCameraAssigned(cameraId, site) || !allowsDrop(site, tileId))
        return;
    stopStreamOfRow(rowOf(tileId));
    assignDropped(tileId, cameraId, site);
    LiveTiming::begin(keyFor(site, cameraId), QStringLiteral("drop"));
    startStreamOfRow(rowOf(tileId));
}

void MatrixViewModel::assignDropped(const QString& tileId, const QString& cameraId,
                                    const QString& siteId) {
    const QScopedValueRollback dropping(m_dropping, true);
    m_tileLayout->assignCamera(tileId, cameraId, siteId);
}

void MatrixViewModel::restartStream(const QString& tileId) { startStreamOfRow(rowOf(tileId)); }

void MatrixViewModel::closeTile(const QString& tileId) {
    if (!m_tileLayout)
        return;
    stopStreamOfRow(rowOf(tileId));
    m_tileLayout->removeTile(tileId);
}

QVariantMap MatrixViewModel::fullScreenParams(const QString& tileId) const {
    const int row = rowOf(tileId);
    const QVariantMap camera = cameraDataOfRow(row);
    const QString name = camera.value(QStringLiteral("cameraName")).toString();
    const QString site = camera.value(QStringLiteral("siteName")).toString();
    return {
        {QStringLiteral("cameraId"), row < 0 ? QString() : keyOfRow(row)},
        // Another site's camera names its site, as on its tile.
        {QStringLiteral("cameraName"),
         site.isEmpty() ? name : tr("%1 · %2").arg(name, site)},
        {QStringLiteral("subRestreamUrl"), camera.value(QStringLiteral("cameraSubRestreamUrl"))},
        {QStringLiteral("mainRestreamUrl"),
         camera.value(QStringLiteral("cameraMainRestreamUrl")).toString()},
        {QStringLiteral("isRecording"), camera.value(QStringLiteral("cameraRecording")).toBool()},
        {QStringLiteral("hasSubStream"),
         !camera.value(QStringLiteral("cameraSubRtspUrl")).toString().isEmpty()},
    };
}

void MatrixViewModel::requestStream(const QString& cameraId, bool start) {
    if (!m_cameras)
        return;
    if (start)
        m_cameras->startRestream(cameraId, true);
    else
        m_cameras->stopRestream(cameraId, true);
}

void MatrixViewModel::requestSiteStream(const QString& siteId, const QString& cameraId,
                                        bool start) {
    if (!m_siteCameras)
        return;
    if (start)
        m_siteCameras->startRestream(siteId, cameraId, true);
    else
        m_siteCameras->stopRestream(siteId, cameraId, true);
}

bool MatrixViewModel::isOtherSite(const QString& siteId) const {
    return m_tileLayout && !siteId.isEmpty() && siteId != m_tileLayout->activeSiteId();
}

QString MatrixViewModel::keyFor(const QString& siteId, const QString& cameraId) const {
    if (cameraId.isEmpty() || !isOtherSite(siteId))
        return cameraId;
    return CameraKey::make(siteId, cameraId, m_tileLayout->activeSiteId());
}

QString MatrixViewModel::keyOfRow(int row) const {
    const QModelIndex idx = index(row, 0);
    return keyFor(idx.data(TileLayoutModel::TileSiteIdRole).toString(),
                  idx.data(TileLayoutModel::TileCameraIdRole).toString());
}

int MatrixViewModel::rowOf(const QString& tileId) const {
    for (int row = 0; row < rowCount(); ++row)
        if (index(row, 0).data(TileLayoutModel::TileIdRole).toString() == tileId)
            return row;
    return -1;
}

QString MatrixViewModel::cameraOf(const QString& tileId) const {
    const int row = rowOf(tileId);
    return row < 0 ? QString() : index(row, 0).data(TileLayoutModel::TileCameraIdRole).toString();
}

QVariantMap MatrixViewModel::cameraDataOfRow(int row) const {
    if (row < 0 || row >= rowCount())
        return {};
    const QModelIndex idx = index(row, 0);
    const QString cameraId = idx.data(TileLayoutModel::TileCameraIdRole).toString();
    const QString siteId = idx.data(TileLayoutModel::TileSiteIdRole).toString();
    if (cameraId.isEmpty())
        return {};
    if (isOtherSite(siteId))
        return m_siteCameras ? m_siteCameras->camera(siteId, cameraId) : QVariantMap();
    return m_cameras ? m_cameras->cameraById(cameraId) : QVariantMap();
}

QList<int> MatrixViewModel::rowsShowing(const QString& key) const {
    QList<int> rows;
    if (key.isEmpty())
        return rows;
    for (int row = 0; row < rowCount(); ++row)
        if (keyOfRow(row) == key)
            rows.append(row);
    return rows;
}

void MatrixViewModel::emitSiteStates() {
    if (rowCount() > 0)
        emit dataChanged(index(0, 0), index(rowCount() - 1, 0),
                         {SiteSignedOutRole, SiteCodeRole, SiteColorRole, ShowSiteBadgeRole,
                          TimeZoneRole, AccessibleNameRole});
}

QString MatrixViewModel::tileSite(const QString& siteId) const {
    return siteId.isEmpty() && m_tileLayout ? m_tileLayout->activeSiteId() : siteId;
}

void MatrixViewModel::setSiteBadgeMode(const QString& mode) {
    if (m_siteBadgeMode == mode)
        return;
    m_siteBadgeMode = mode;
    emitSiteStates();
    emit siteBadgeModeChanged();
}

void MatrixViewModel::setSiteFacts(SiteFacts* facts) {
    if (m_siteFacts == facts)
        return;
    if (m_siteFacts)
        disconnect(m_siteFacts, nullptr, this, nullptr);
    m_siteFacts = facts;
    if (facts) {
        connect(facts, &SiteFacts::badgesChanged, this, &MatrixViewModel::emitSiteStates);
        connect(facts, &SiteFacts::factsChanged, this, &MatrixViewModel::emitSiteStates);
    }
    emitSiteStates();
    emit siteFactsChanged();
}

void MatrixViewModel::emitCameraRows(const QString& key, const QList<int>& roles) {
    for (int row : rowsShowing(key))
        emit dataChanged(index(row, 0), index(row, 0), roles);
}

void MatrixViewModel::startStreamOfRow(int row) {
    if (row < 0 || row >= rowCount())
        return;
    const QModelIndex idx = index(row, 0);
    const QString cameraId = idx.data(TileLayoutModel::TileCameraIdRole).toString();
    const QString siteId = idx.data(TileLayoutModel::TileSiteIdRole).toString();
    if (cameraId.isEmpty())
        return;
    if (isOtherSite(siteId))
        requestSiteStream(siteId, cameraId, true);
    else
        requestStream(cameraId, true);
}

void MatrixViewModel::stopStreamOfRow(int row) {
    if (row < 0 || row >= rowCount())
        return;
    const QModelIndex idx = index(row, 0);
    const QString cameraId = idx.data(TileLayoutModel::TileCameraIdRole).toString();
    const QString siteId = idx.data(TileLayoutModel::TileSiteIdRole).toString();
    if (cameraId.isEmpty())
        return;
    if (isOtherSite(siteId))
        requestSiteStream(siteId, cameraId, false);
    else
        requestStream(cameraId, false);
}

void MatrixViewModel::requestStreamsForRows(int first, int last) {
    for (int row = first; row <= last; ++row)
        startStreamOfRow(row);
}

void MatrixViewModel::resetRetry(const QString& key) {
    auto it = m_retries.find(key);
    if (it == m_retries.end())
        return;
    const bool wasWaiting = it->timer->isActive();
    it->timer->stop();
    it->delayMs = kFirstRetryMs;
    if (wasWaiting)
        emitCameraRows(key, {AwaitingRestreamRole});
}

void MatrixViewModel::scheduleRetry(const QString& key) {
    Retry& retry = m_retries[key];
    if (!retry.timer) {
        retry.timer = new QTimer(this);
        retry.timer->setSingleShot(true);
        connect(retry.timer, &QTimer::timeout, this, [this, key] {
            emitCameraRows(key, {AwaitingRestreamRole});
            const QList<int> rows = rowsShowing(key);
            if (!rows.isEmpty())
                startStreamOfRow(rows.first());
        });
    }
    retry.timer->start(retry.delayMs);
    retry.delayMs = std::min(retry.delayMs * 2, kMaxRetryMs);
    emitCameraRows(key, {AwaitingRestreamRole});
}

void MatrixViewModel::onRestreamStateChanged(const QString& key, bool sub) {
    if (!sub || rowsShowing(key).isEmpty())
        return;
    resetRetry(key);
    // Passing through "" makes the tile reopen even an unchanged URL.
    m_blankedUrls.insert(key);
    emitCameraRows(key, {RestreamUrlRole});
    m_blankedUrls.remove(key);
    emitCameraRows(key, {RestreamUrlRole});
}

void MatrixViewModel::onRestreamStartFailed(const QString& key, bool sub) {
    if (sub && !rowsShowing(key).isEmpty())
        scheduleRetry(key);
}

void MatrixViewModel::onCamerasReset() {
    // The camera list may have arrived after the tiles asked for their
    // streams, when no camera was known yet, so tiles without one ask again.
    for (int row = 0; row < rowCount(); ++row) {
        const QModelIndex idx = index(row, 0);
        emit dataChanged(idx, idx, kCameraRoles);
        if (idx.data(HasCameraRole).toBool() && idx.data(RestreamUrlRole).toString().isEmpty())
            startStreamOfRow(row);
    }
}

void MatrixViewModel::onSiteCamerasChanged(const QString& siteId) {
    for (int row = 0; row < rowCount(); ++row) {
        const QModelIndex idx = index(row, 0);
        if (idx.data(TileLayoutModel::TileSiteIdRole).toString() != siteId ||
            !isOtherSite(siteId))
            continue;
        emit dataChanged(idx, idx, kCameraRoles);
        if (idx.data(HasCameraRole).toBool() && idx.data(RestreamUrlRole).toString().isEmpty())
            startStreamOfRow(row);
    }
}

void MatrixViewModel::onBackendRecovered() {
    // A URL from before the outage may be dead, so every active-site tile
    // asks again.
    for (int row = 0; row < rowCount(); ++row)
        if (!isOtherSite(index(row, 0).data(TileLayoutModel::TileSiteIdRole).toString()))
            startStreamOfRow(row);
}

void MatrixViewModel::onTilesChanged(const QModelIndex& topLeft, const QModelIndex& bottomRight,
                                     const QList<int>& roles) {
    if (!roles.isEmpty() && !roles.contains(TileLayoutModel::TileCameraIdRole))
        return;
    for (int row = topLeft.row(); row <= bottomRight.row(); ++row) {
        const QModelIndex idx = index(row, 0);
        resetRetry(keyOfRow(row));
        emit dataChanged(idx, idx, kCameraRoles);
        // A camera assigned outside a drop (the first run's layout, another
        // matrix window) asks for its stream here, unless it already has one.
        if (!m_dropping && idx.data(HasCameraRole).toBool() &&
            idx.data(RestreamUrlRole).toString().isEmpty())
            startStreamOfRow(row);
    }
}

qreal MatrixViewModel::rowHeight(qreal gridWidth, qreal gridHeight, int lastRow, int columns,
                                 int fixedRows) {
    const qreal cell = gridWidth / std::max(1, columns) * 9 / 16;
    const int rows = fixedRows > 0 ? fixedRows : std::max(1, lastRow + 1);
    return std::min(cell, gridHeight / rows);
}

qreal MatrixViewModel::columnWidth(qreal gridWidth, qreal rowHeight, int columns, int fixedRows) {
    const qreal share = gridWidth / std::max(1, columns);
    return fixedRows > 0 ? std::min(share, rowHeight * 16 / 9) : share;
}
