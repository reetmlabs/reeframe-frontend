// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "MatrixViewModel.h"
#include "CameraModel.h"
#include "TileLayoutModel.h"

#include <QTimer>
#include <algorithm>
#include <cmath>

namespace {

const QList<int> kCameraRoles = {MatrixViewModel::HasCameraRole,
                                 MatrixViewModel::CameraNameRole,
                                 MatrixViewModel::CameraLocationRole,
                                 MatrixViewModel::CameraRecordingRole,
                                 MatrixViewModel::RestreamUrlRole,
                                 MatrixViewModel::AwaitingRestreamRole};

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
            connect(cameras, &CameraModel::restreamStateChanged, this,
                    &MatrixViewModel::onRestreamStateChanged),
            connect(cameras, &CameraModel::restreamStartFailed, this,
                    &MatrixViewModel::onRestreamStartFailed),
            connect(cameras, &CameraModel::recordingStateChanged, this,
                    [this](const QString& cameraId, bool) {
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

QVariant MatrixViewModel::data(const QModelIndex& index, int role) const {
    if (role < HasCameraRole)
        return QIdentityProxyModel::data(index, role);
    const QString cameraId = QIdentityProxyModel::data(index, TileLayoutModel::TileCameraIdRole)
                                 .toString();
    switch (role) {
    case HasCameraRole:
        return !cameraId.isEmpty();
    case AwaitingRestreamRole: {
        const auto it = m_retries.constFind(cameraId);
        return it != m_retries.cend() && it->timer && it->timer->isActive();
    }
    case RestreamUrlRole:
        if (cameraId.isEmpty() || m_blankedUrls.contains(cameraId))
            return QString();
        break;
    default:
        break;
    }
    const QVariantMap camera = cameraData(cameraId);
    switch (role) {
    case CameraNameRole:
        return camera.value(QStringLiteral("cameraName")).toString();
    case CameraLocationRole:
        return camera.value(QStringLiteral("cameraLocation")).toString();
    case CameraRecordingRole:
        return camera.value(QStringLiteral("cameraRecording")).toBool();
    case RestreamUrlRole:
        return camera.value(QStringLiteral("cameraSubRestreamUrl")).toString();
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
    return names;
}

void MatrixViewModel::dropOnGrid(const QString& cameraId, qreal x, qreal y, qreal gridWidth,
                                 qreal rowHeight) {
    if (!m_tileLayout || cameraId.isEmpty() || m_tileLayout->hasCameraAssigned(cameraId))
        return;
    const QString tileId = m_tileLayout->addTile();
    if (tileId.isEmpty())
        return;
    const int col = gridWidth > 0
                        ? std::clamp(int(std::lround(x / (gridWidth / kColumns))), 0, kColumns - 1)
                        : 0;
    const int row = rowHeight > 0 ? std::max(0, int(std::lround(y / rowHeight))) : 0;
    m_tileLayout->moveTileWithPush(tileId, col, row);
    m_tileLayout->assignCamera(tileId, cameraId);
    startStream(cameraId);
}

void MatrixViewModel::dropOnTile(const QString& tileId, const QString& cameraId) {
    if (!m_tileLayout || cameraId.isEmpty() || m_tileLayout->hasCameraAssigned(cameraId))
        return;
    const QString previous = cameraOf(tileId);
    if (!previous.isEmpty())
        requestStream(previous, false);
    m_tileLayout->assignCamera(tileId, cameraId);
    startStream(cameraId);
}

void MatrixViewModel::restartStream(const QString& tileId) {
    startStream(cameraOf(tileId));
}

void MatrixViewModel::closeTile(const QString& tileId) {
    if (!m_tileLayout)
        return;
    const QString cameraId = cameraOf(tileId);
    if (!cameraId.isEmpty())
        requestStream(cameraId, false);
    m_tileLayout->removeTile(tileId);
}

QVariantMap MatrixViewModel::fullScreenParams(const QString& tileId) const {
    const QString cameraId = cameraOf(tileId);
    const QVariantMap camera = cameraData(cameraId);
    return {
        {QStringLiteral("cameraId"), cameraId},
        {QStringLiteral("cameraName"), camera.value(QStringLiteral("cameraName"))},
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

QString MatrixViewModel::cameraOf(const QString& tileId) const {
    for (int row = 0; row < rowCount(); ++row) {
        const QModelIndex idx = index(row, 0);
        if (idx.data(TileLayoutModel::TileIdRole).toString() == tileId)
            return idx.data(TileLayoutModel::TileCameraIdRole).toString();
    }
    return {};
}

QVariantMap MatrixViewModel::cameraData(const QString& cameraId) const {
    if (!m_cameras || cameraId.isEmpty())
        return {};
    return m_cameras->cameraById(cameraId);
}

QList<int> MatrixViewModel::rowsShowing(const QString& cameraId) const {
    QList<int> rows;
    if (cameraId.isEmpty())
        return rows;
    for (int row = 0; row < rowCount(); ++row) {
        if (index(row, 0).data(TileLayoutModel::TileCameraIdRole).toString() == cameraId)
            rows.append(row);
    }
    return rows;
}

void MatrixViewModel::emitCameraRows(const QString& cameraId, const QList<int>& roles) {
    for (int row : rowsShowing(cameraId))
        emit dataChanged(index(row, 0), index(row, 0), roles);
}

void MatrixViewModel::startStream(const QString& cameraId) {
    if (!cameraId.isEmpty())
        requestStream(cameraId, true);
}

void MatrixViewModel::requestStreamsForRows(int first, int last) {
    for (int row = first; row <= last; ++row)
        startStream(index(row, 0).data(TileLayoutModel::TileCameraIdRole).toString());
}

void MatrixViewModel::resetRetry(const QString& cameraId) {
    auto it = m_retries.find(cameraId);
    if (it == m_retries.end())
        return;
    const bool wasWaiting = it->timer->isActive();
    it->timer->stop();
    it->delayMs = kFirstRetryMs;
    if (wasWaiting)
        emitCameraRows(cameraId, {AwaitingRestreamRole});
}

void MatrixViewModel::scheduleRetry(const QString& cameraId) {
    Retry& retry = m_retries[cameraId];
    if (!retry.timer) {
        retry.timer = new QTimer(this);
        retry.timer->setSingleShot(true);
        connect(retry.timer, &QTimer::timeout, this, [this, cameraId] {
            emitCameraRows(cameraId, {AwaitingRestreamRole});
            if (!rowsShowing(cameraId).isEmpty())
                startStream(cameraId);
        });
    }
    retry.timer->start(retry.delayMs);
    retry.delayMs = std::min(retry.delayMs * 2, kMaxRetryMs);
    emitCameraRows(cameraId, {AwaitingRestreamRole});
}

void MatrixViewModel::onRestreamStateChanged(const QString& cameraId, const QString&, bool sub) {
    if (!sub || rowsShowing(cameraId).isEmpty())
        return;
    resetRetry(cameraId);
    // Passing through "" makes the tile reopen even an unchanged URL.
    m_blankedUrls.insert(cameraId);
    emitCameraRows(cameraId, {RestreamUrlRole});
    m_blankedUrls.remove(cameraId);
    emitCameraRows(cameraId, {RestreamUrlRole});
}

void MatrixViewModel::onRestreamStartFailed(const QString& cameraId, bool sub) {
    if (sub && !rowsShowing(cameraId).isEmpty())
        scheduleRetry(cameraId);
}

void MatrixViewModel::onCamerasReset() {
    // The camera list may have arrived after the tiles asked for their
    // streams, when no camera was known yet, so tiles without one ask again.
    for (int row = 0; row < rowCount(); ++row) {
        const QModelIndex idx = index(row, 0);
        emit dataChanged(idx, idx, kCameraRoles);
        if (idx.data(HasCameraRole).toBool() && idx.data(RestreamUrlRole).toString().isEmpty())
            startStream(idx.data(TileLayoutModel::TileCameraIdRole).toString());
    }
}

void MatrixViewModel::onBackendRecovered() {
    // A URL from before the outage may be dead, so every tile asks again.
    requestStreamsForRows(0, rowCount() - 1);
}

void MatrixViewModel::onTilesChanged(const QModelIndex& topLeft, const QModelIndex& bottomRight,
                                     const QList<int>& roles) {
    if (!roles.isEmpty() && !roles.contains(TileLayoutModel::TileCameraIdRole))
        return;
    for (int row = topLeft.row(); row <= bottomRight.row(); ++row) {
        const QModelIndex idx = index(row, 0);
        resetRetry(idx.data(TileLayoutModel::TileCameraIdRole).toString());
        emit dataChanged(idx, idx, kCameraRoles);
    }
}
