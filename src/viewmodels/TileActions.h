// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class MatrixViewModel;

// What a matrix tile's hover row, its right-click menu and the Live keys
// (Enter, S, R, Delete) do: enlarge, snapshot, start or stop recording,
// replay the last 30 seconds, remove. The keys act on the current tile,
// the one last clicked or right-clicked.
class TileActions : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(MatrixViewModel* tiles READ tiles WRITE setTiles NOTIFY tilesChanged)
    Q_PROPERTY(QString currentTileId READ currentTileId WRITE setCurrentTileId NOTIFY currentChanged)
    // The current tile's camera is recording, for the menu's wording.
    Q_PROPERTY(bool currentRecording READ currentRecording NOTIFY currentChanged)
    // With several matrices open, only the focused one answers the tile
    // commands and sets what they offer.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

  public:
    explicit TileActions(QObject* parent = nullptr);

    MatrixViewModel* tiles() const { return m_tiles; }
    void setTiles(MatrixViewModel* tiles);
    QString currentTileId() const { return m_currentTileId; }
    void setCurrentTileId(const QString& id);
    bool currentRecording() const;
    bool active() const { return m_active; }
    void setActive(bool active);

    Q_INVOKABLE void enlarge(const QString& tileId);
    // Saves the picture on screen to the snapshot folder and says where.
    Q_INVOKABLE void snapshot(const QString& tileId);
    Q_INVOKABLE void toggleRecording(const QString& tileId);
    // Plays the tile's camera from 30 seconds ago, the other tiles stay live.
    Q_INVOKABLE void replay(const QString& tileId);
    Q_INVOKABLE void remove(const QString& tileId);
    // The tile's camera in a window of its own.
    Q_INVOKABLE void openWindow(const QString& tileId);

    static constexpr int kReplaySecs = 30;
    // Pictures/Reeframe unless set, for tests.
    void setSnapshotDir(const QString& dir) { m_snapshotDir = dir; }
    QString snapshotDir() const;
    // "Front Door 2026-12-26 14-05-30.jpg", safe as a file name.
    static QString snapshotName(const QString& cameraName, const QDateTime& at);

  signals:
    void tilesChanged();
    void currentChanged();
    void activeChanged();
    // The full camera view should open with these parameters.
    void fullScreenRequested(const QVariantMap& params);

  private:
    void onCommand(const QString& id);
    void syncCommands();
    QVariantMap camera(const QString& tileId) const;

    QPointer<MatrixViewModel> m_tiles;
    QString m_currentTileId;
    QString m_snapshotDir;
    bool m_active = true;
};
