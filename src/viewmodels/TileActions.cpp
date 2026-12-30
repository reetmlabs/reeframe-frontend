// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "TileActions.h"
#include "CameraModel.h"
#include "TileLayoutModel.h"
#include "CommandRegistry.h"
#include "LiveVideoSink.h"
#include "MatrixViewModel.h"
#include "MatrixWindows.h"
#include "QmlInstance.h"
#include "TimelineController.h"
#include "ToastHub.h"
#include "VideoSinkRegistry.h"
#include <QDir>
#include <QImage>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {
const QStringList kTileCommands{QStringLiteral("tile.enlarge"), QStringLiteral("tile.snapshot"),
                                QStringLiteral("tile.record"), QStringLiteral("tile.remove"),
                                QStringLiteral("tile.window")};

void toast(const QString& message) {
    if (auto* toasts = QmlInstance<ToastHub>::find())
        toasts->show(message);
}
} // namespace

TileActions::TileActions(QObject* parent) : QObject(parent) {
    if (auto* commands = QmlInstance<CommandRegistry>::find())
        connect(commands, &CommandRegistry::triggered, this, &TileActions::onCommand);
    if (auto* windows = QmlInstance<MatrixWindows>::find())
        connect(windows, &MatrixWindows::windowsChanged, this, &TileActions::syncCommands);
    syncCommands();
}

void TileActions::setTiles(MatrixViewModel* tiles) {
    if (m_tiles == tiles)
        return;
    if (m_tiles)
        disconnect(m_tiles, nullptr, this, nullptr);
    m_tiles = tiles;
    if (tiles) {
        // Recording states and removed tiles change what the current one offers.
        connect(tiles, &QAbstractItemModel::dataChanged, this, &TileActions::currentChanged);
        connect(tiles, &QAbstractItemModel::rowsRemoved, this, [this] {
            if (!m_currentTileId.isEmpty() && camera(m_currentTileId).isEmpty())
                setCurrentTileId({});
        });
        connect(this, &TileActions::currentChanged, this, &TileActions::syncCommands);
    }
    emit tilesChanged();
    emit currentChanged();
}

void TileActions::setCurrentTileId(const QString& id) {
    if (m_currentTileId == id)
        return;
    m_currentTileId = id;
    emit currentChanged();
}

void TileActions::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    syncCommands();
}

bool TileActions::currentRecording() const {
    return camera(m_currentTileId).value(QStringLiteral("isRecording")).toBool();
}

QVariantMap TileActions::camera(const QString& tileId) const {
    if (!m_tiles || tileId.isEmpty())
        return {};
    const QVariantMap params = m_tiles->fullScreenParams(tileId);
    if (params.value(QStringLiteral("cameraId")).toString().isEmpty())
        return {};
    return params;
}

void TileActions::enlarge(const QString& tileId) {
    const QVariantMap params = camera(tileId);
    if (!params.isEmpty())
        emit fullScreenRequested(params);
}

void TileActions::snapshot(const QString& tileId) {
    const QVariantMap params = camera(tileId);
    if (params.isEmpty())
        return;
    auto* timeline = QmlInstance<TimelineController>::find();
    if (timeline && !timeline->isLive()) {
        toast(tr("Snapshots are taken from live video. Go live (L) first."));
        return;
    }
    auto* registry = QmlInstance<VideoSinkRegistry>::find();
    auto* sink = registry ? qobject_cast<LiveVideoSink*>(
                                registry->sinkFor(params.value(QStringLiteral("cameraId")).toString()))
                          : nullptr;
    const QImage image = sink ? sink->lastFrame().toImage() : QImage();
    if (image.isNull()) {
        toast(tr("No picture yet to save."));
        return;
    }
    const QString dir = snapshotDir();
    const QString path = QDir(dir).filePath(
        snapshotName(params.value(QStringLiteral("cameraName")).toString(),
                     QDateTime::currentDateTime()));
    if (!QDir().mkpath(dir) || !image.save(path, "JPG", 92)) {
        toast(tr("The snapshot could not be saved to %1.").arg(QDir::toNativeSeparators(dir)));
        return;
    }
    toast(tr("Snapshot saved to %1").arg(QDir::toNativeSeparators(path)));
}

void TileActions::toggleRecording(const QString& tileId) {
    const QVariantMap params = camera(tileId);
    auto* cameras = QmlInstance<CameraModel>::find();
    if (params.isEmpty() || !cameras)
        return;
    const QString key = params.value(QStringLiteral("cameraId")).toString();
    if (params.value(QStringLiteral("isRecording")).toBool())
        cameras->stopRecording(key);
    else
        cameras->startRecording(key);
}

void TileActions::replay(const QString& tileId) {
    const QVariantMap params = camera(tileId);
    auto* timeline = QmlInstance<TimelineController>::find();
    if (params.isEmpty() || !timeline)
        return;
    const QString at =
        QDateTime::currentDateTimeUtc().addSecs(-kReplaySecs).toString(Qt::ISODateWithMs);
    timeline->seekTo(at, params.value(QStringLiteral("cameraId")).toString());
    if (!timeline->isPlaying())
        timeline->togglePlayPause();
}

void TileActions::openWindow(const QString& tileId) {
    const QVariantMap params = camera(tileId);
    if (auto* windows = QmlInstance<MatrixWindows>::find(); windows && !params.isEmpty())
        windows->openCamera(params);
}

void TileActions::remove(const QString& tileId) {
    if (m_tiles && !tileId.isEmpty())
        m_tiles->closeTile(tileId);
}

QString TileActions::snapshotDir() const {
    if (!m_snapshotDir.isEmpty())
        return m_snapshotDir;
    return QDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation))
        .filePath(QStringLiteral("Reeframe"));
}

QString TileActions::snapshotName(const QString& cameraName, const QDateTime& at) {
    QString name = cameraName.trimmed();
    name.replace(QRegularExpression(QStringLiteral("[/\\\\:*?\"<>|\\x00-\\x1f]")), QStringLiteral("-"));
    if (name.isEmpty())
        name = QStringLiteral("Camera");
    return QStringLiteral("%1 %2.jpg").arg(name, at.toString(QStringLiteral("yyyy-MM-dd HH-mm-ss")));
}

void TileActions::onCommand(const QString& id) {
    if (!m_active || !kTileCommands.contains(id) || camera(m_currentTileId).isEmpty())
        return;
    if (id == QLatin1String("tile.enlarge"))
        enlarge(m_currentTileId);
    else if (id == QLatin1String("tile.snapshot"))
        snapshot(m_currentTileId);
    else if (id == QLatin1String("tile.record"))
        toggleRecording(m_currentTileId);
    else if (id == QLatin1String("tile.remove"))
        remove(m_currentTileId);
    else if (id == QLatin1String("tile.window"))
        openWindow(m_currentTileId);
}

void TileActions::syncCommands() {
    auto* commands = QmlInstance<CommandRegistry>::find();
    if (!commands || !m_active)
        return;
    const bool has = !camera(m_currentTileId).isEmpty();
    for (const QString& id : kTileCommands)
        commands->setEnabled(id, has, has ? QString() : tr("Click a tile first"));
    auto* windows = QmlInstance<MatrixWindows>::find();
    if (has && windows && !windows->canOpenWindow())
        commands->setEnabled(QStringLiteral("tile.window"), false, windows->limitText());
}
