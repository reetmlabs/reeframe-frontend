// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QHash>
#include <QIdentityProxyModel>
#include <QPointer>
#include <QSet>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class CameraModel;
class QTimer;
class TileLayoutModel;

// The Matrix screen's tiles: TileLayoutModel's rows, each with the data of
// the camera it shows and its live sub stream. It asks the backend for a
// tile's restream when the tile appears, retries a failed request after 2,
// 4, 8 and then every 10 seconds, and asks again after the backend recovers.
class MatrixViewModel : public QIdentityProxyModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(TileLayoutModel* tileLayout READ tileLayout WRITE setTileLayout NOTIFY
                   tileLayoutChanged)
    Q_PROPERTY(CameraModel* cameras READ cameras WRITE setCameras NOTIFY camerasChanged)

  public:
    // Added to TileLayoutModel's roles (tileId, tileCol, ..., tileCameraId).
    enum Role {
        HasCameraRole = Qt::UserRole + 100,
        CameraNameRole,
        CameraLocationRole,
        CameraRecordingRole,
        // The tile's live sub stream, or "" while there is none.
        RestreamUrlRole,
        // True while a failed restream request waits to be retried.
        AwaitingRestreamRole,
    };
    Q_ENUM(Role)

    explicit MatrixViewModel(QObject* parent = nullptr);

    TileLayoutModel* tileLayout() const { return m_tileLayout; }
    void setTileLayout(TileLayoutModel* tileLayout);
    CameraModel* cameras() const { return m_cameras; }
    void setCameras(CameraModel* cameras);

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    // A camera dropped on empty grid space at (x, y) gets a new tile in the
    // cell there, pushing tiles in the way to the right. A camera already on
    // a tile isn't placed twice.
    Q_INVOKABLE void dropOnGrid(const QString& cameraId, qreal x, qreal y, qreal gridWidth,
                                qreal rowHeight);
    // A camera dropped on a tile replaces the camera the tile showed.
    Q_INVOKABLE void dropOnTile(const QString& tileId, const QString& cameraId);
    // Asks for a fresh sub stream, for a tile whose stream stalled.
    Q_INVOKABLE void restartStream(const QString& tileId);
    // Stops the tile's sub stream and removes the tile.
    Q_INVOKABLE void closeTile(const QString& tileId);
    // What the full camera view needs to open on this tile's camera.
    Q_INVOKABLE QVariantMap fullScreenParams(const QString& tileId) const;

    // The grid has 8 columns.
    static constexpr int kColumns = 8;
    static constexpr int kFirstRetryMs = 2000;
    static constexpr int kMaxRetryMs = 10000;

  signals:
    void tileLayoutChanged();
    void camerasChanged();

  protected:
    // Starts or stops a camera's sub restream through CameraModel. Unit
    // tests override it to see the requests without a backend.
    virtual void requestStream(const QString& cameraId, bool start);

  private:
    struct Retry {
        QTimer* timer = nullptr;
        int delayMs = kFirstRetryMs;
    };

    QString cameraOf(const QString& tileId) const;
    QVariantMap cameraData(const QString& cameraId) const;
    QList<int> rowsShowing(const QString& cameraId) const;
    void emitCameraRows(const QString& cameraId, const QList<int>& roles);
    void startStream(const QString& cameraId);
    void requestStreamsForRows(int first, int last);
    void resetRetry(const QString& cameraId);
    void scheduleRetry(const QString& cameraId);
    void onRestreamStateChanged(const QString& cameraId, const QString& url, bool sub);
    void onRestreamStartFailed(const QString& cameraId, bool sub);
    void onCamerasReset();
    void onBackendRecovered();
    void onTilesChanged(const QModelIndex& topLeft, const QModelIndex& bottomRight,
                        const QList<int>& roles);

    QPointer<TileLayoutModel> m_tileLayout;
    QPointer<CameraModel> m_cameras;
    QList<QMetaObject::Connection> m_cameraConnections;
    QHash<QString, Retry> m_retries;
    // Cameras whose URL reads as "" for a moment, so a tile reopens a
    // stream even when the backend hands back the same URL.
    QSet<QString> m_blankedUrls;
};
