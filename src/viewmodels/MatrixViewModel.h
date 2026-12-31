// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QHash>
#include <QIdentityProxyModel>
#include <QPointer>
#include <QSet>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include "MultiSiteViewModel.h"
#include "SiteCameraDirectory.h"
#include "SiteFacts.h"

class CameraModel;
class QTimer;
class TileLayoutModel;

// The Matrix screen's tiles: TileLayoutModel's rows, each with the data of
// the camera it shows and its live sub stream. It asks the backend for a
// tile's restream when the tile appears, retries a failed request after 2,
// 4, 8 and then every 10 seconds, and asks again after the backend recovers.
// A tile shows a camera of one site: the active site's through CameraModel,
// any other site's through SiteCameraDirectory, each over that site's own
// session. A drop that would add a site goes through the multi-site limit.
class MatrixViewModel : public QIdentityProxyModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(TileLayoutModel* tileLayout READ tileLayout WRITE setTileLayout NOTIFY
                   tileLayoutChanged)
    Q_PROPERTY(CameraModel* cameras READ cameras WRITE setCameras NOTIFY camerasChanged)
    Q_PROPERTY(SiteCameraDirectory* siteCameras READ siteCameras WRITE setSiteCameras NOTIFY
                   camerasChanged)
    Q_PROPERTY(MultiSiteViewModel* multiSite READ multiSite WRITE setMultiSite NOTIFY
                   multiSiteChanged)
    // Site badges and time zones of the tiles' sites.
    Q_PROPERTY(SiteFacts* siteFacts READ siteFacts WRITE setSiteFacts NOTIFY siteFactsChanged)
    // When tiles show the badge: "auto" (while the layout mixes sites),
    // "always" or "never".
    Q_PROPERTY(QString siteBadgeMode READ siteBadgeMode WRITE setSiteBadgeMode NOTIFY
                   siteBadgeModeChanged)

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
        // The tile's camera belongs to a site other than the active one: it
        // names its site.
        OtherSiteRole,
        SiteNameRole,
        // The camera key (see CameraKey.h) that tiles, recordings, snapshots
        // and the enlarged view use for the tile's camera.
        CameraKeyRole,
        // Another site's tile whose site isn't signed in: it offers Sign in.
        SiteSignedOutRole,
        // The site badge: short code, colour, and whether tiles show it
        // (only while the layout mixes sites).
        SiteCodeRole,
        SiteColorRole,
        ShowSiteBadgeRole,
        // The tile's site's time zone when it differs from this computer's.
        TimeZoneRole,
        // What assistive tools read for the tile: the camera, plus its site
        // whenever the badge shows ("Lobby, Depot East").
        AccessibleNameRole,
    };
    Q_ENUM(Role)

    explicit MatrixViewModel(QObject* parent = nullptr);

    TileLayoutModel* tileLayout() const { return m_tileLayout; }
    void setTileLayout(TileLayoutModel* tileLayout);
    CameraModel* cameras() const { return m_cameras; }
    void setCameras(CameraModel* cameras);
    SiteCameraDirectory* siteCameras() const { return m_siteCameras; }
    void setSiteCameras(SiteCameraDirectory* siteCameras);
    SiteFacts* siteFacts() const { return m_siteFacts; }
    void setSiteFacts(SiteFacts* facts);
    QString siteBadgeMode() const { return m_siteBadgeMode; }
    void setSiteBadgeMode(const QString& mode);
    MultiSiteViewModel* multiSite() const { return m_multiSite; }
    void setMultiSite(MultiSiteViewModel* multiSite) {
        m_multiSite = multiSite;
        emit multiSiteChanged();
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    // A camera dropped on empty grid space at (x, y) gets a new tile in the
    // cell there, pushing tiles in the way to the right. A camera already on
    // a tile isn't placed twice. siteId empty means the active site.
    Q_INVOKABLE void dropOnGrid(const QString& cameraId, qreal x, qreal y, qreal columnWidth,
                                qreal rowHeight, const QString& siteId = {});
    // A camera dropped on a tile replaces the camera the tile showed.
    Q_INVOKABLE void dropOnTile(const QString& tileId, const QString& cameraId,
                                const QString& siteId = {});
    // Asks for a fresh sub stream, for a tile whose stream stalled.
    Q_INVOKABLE void restartStream(const QString& tileId);
    // Stops the tile's sub stream and removes the tile.
    Q_INVOKABLE void closeTile(const QString& tileId);
    // What the full camera view needs to open on this tile's camera.
    Q_INVOKABLE QVariantMap fullScreenParams(const QString& tileId) const;
    // The height of a grid row: cells keep video's 16:9 shape, so a 2 x 2
    // tile is 16:9, unless rows up to lastRow need to be lower to fit.
    Q_INVOKABLE static qreal rowHeight(qreal gridWidth, qreal gridHeight, int lastRow,
                                       int columns = kColumns, int fixedRows = 0);
    // A template's cells stay 16:9: narrower than the grid's share when the
    // rows must fit the height. A custom grid always fills the width.
    Q_INVOKABLE static qreal columnWidth(qreal gridWidth, qreal rowHeight, int columns,
                                         int fixedRows);

    // The grid has 8 columns.
    static constexpr int kColumns = 8;
    static constexpr int kFirstRetryMs = 2000;
    static constexpr int kMaxRetryMs = 10000;

  signals:
    void tileLayoutChanged();
    void camerasChanged();
    void multiSiteChanged();
    void siteFactsChanged();
    void siteBadgeModeChanged();

  protected:
    // Starts or stops a camera's sub restream through CameraModel. Unit
    // tests override it to see the requests without a backend.
    virtual void requestStream(const QString& cameraId, bool start);
    // The same for a camera of another site, through SiteCameraDirectory.
    virtual void requestSiteStream(const QString& siteId, const QString& cameraId, bool start);

  private:
    struct Retry {
        QTimer* timer = nullptr;
        int delayMs = kFirstRetryMs;
    };

    // A tile's stream key: the camera id for the active site, site and
    // camera for another site (camera ids repeat across sites).
    QString keyFor(const QString& siteId, const QString& cameraId) const;
    QString keyOfRow(int row) const;
    bool isOtherSite(const QString& siteId) const;
    int rowOf(const QString& tileId) const;
    QString cameraOf(const QString& tileId) const;
    QVariantMap cameraDataOfRow(int row) const;
    QList<int> rowsShowing(const QString& key) const;
    void emitSiteStates();
    // The site of a tile: its own, or the active site for an empty one.
    QString tileSite(const QString& siteId) const;
    void emitCameraRows(const QString& key, const QList<int>& roles);
    void assignDropped(const QString& tileId, const QString& cameraId, const QString& siteId);
    void startStreamOfRow(int row);
    void stopStreamOfRow(int row);
    void requestStreamsForRows(int first, int last);
    void resetRetry(const QString& key);
    void scheduleRetry(const QString& key);
    void onRestreamStateChanged(const QString& key, bool sub);
    void onRestreamStartFailed(const QString& key, bool sub);
    void onCamerasReset();
    void onSiteCamerasChanged(const QString& siteId);
    // Whether a drop showing cameraId of siteId on tile (or a new tile)
    // stays within the multi-site limit; refuses inline otherwise.
    bool allowsDrop(const QString& siteId, const QString& replacedTileId) const;
    void onBackendRecovered();
    void onTilesChanged(const QModelIndex& topLeft, const QModelIndex& bottomRight,
                        const QList<int>& roles);

    QPointer<TileLayoutModel> m_tileLayout;
    QPointer<CameraModel> m_cameras;
    QPointer<SiteCameraDirectory> m_siteCameras;
    QPointer<MultiSiteViewModel> m_multiSite;
    QPointer<SiteFacts> m_siteFacts;
    bool m_mixed = false;
    // True while a drop assigns a camera; the drop then requests the stream itself.
    bool m_dropping = false;
    QString m_siteBadgeMode = QStringLiteral("auto");
    QList<QMetaObject::Connection> m_cameraConnections;
    QList<QMetaObject::Connection> m_siteCameraConnections;
    QHash<QString, Retry> m_retries;
    // Cameras whose URL reads as "" for a moment, so a tile reopens a
    // stream even when the backend hands back the same URL.
    QSet<QString> m_blankedUrls;
};
