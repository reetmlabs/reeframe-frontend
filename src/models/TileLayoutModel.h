// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QtQml/qqmlregistration.h>
#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QVariantMap>
#include <functional>

class AppDatabase;

struct TileItem {
    QString id;
    int col = 0;
    int row = 0;
    int colSpan = 1;
    int rowSpan = 1;
    QString cameraId;
    // The site the camera belongs to. A layout may mix sites.
    QString siteId;
};

class TileLayoutModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString activeProfileId READ activeProfileId WRITE setActiveProfileId
               NOTIFY activeProfileChanged)
    Q_PROPERTY(QString activeSiteId READ activeSiteId WRITE setActiveSiteId
               NOTIFY activeSiteChanged)
    Q_PROPERTY(int maxOccupiedRow READ maxOccupiedRow NOTIFY layoutChanged)
    // Cameras of the active site on the loaded layout.
    Q_PROPERTY(QStringList assignedCameraIds READ assignedCameraIds NOTIFY layoutChanged)
    // Every site whose cameras the loaded layout shows.
    Q_PROPERTY(QStringList siteIds READ siteIds NOTIFY layoutChanged)

  public:

    // QML's TileLayoutModel singleton is the instance main() created.

    static TileLayoutModel* create(QQmlEngine*, QJSEngine*) { return QmlInstance<TileLayoutModel>::get(); }

    enum Role {
        TileIdRole = Qt::UserRole + 1,
        TileColRole,
        TileRowRole,
        TileColSpanRole,
        TileRowSpanRole,
        TileCameraIdRole,
        TileSiteIdRole,
    };
    Q_ENUM(Role)

    explicit TileLayoutModel(AppDatabase* db, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString activeProfileId() const { return m_activeProfileId; }
    void setActiveProfileId(const QString& id);
    QString activeSiteId() const { return m_activeSiteId; }
    void setActiveSiteId(const QString& id);
    int maxOccupiedRow() const;
    QStringList assignedCameraIds() const;
    QStringList siteIds() const;
    // Names a site for a mixed layout's label ("Name (Site)").
    void setSiteNameResolver(std::function<QString(const QString&)> resolver) {
        m_siteName = std::move(resolver);
    }

    Q_INVOKABLE QString addTile();
    Q_INVOKABLE void removeTile(const QString& tileId);
    Q_INVOKABLE void moveTile(const QString& tileId, int col, int row);
    // For placing a newly-created tile (see MatrixView.qml's grid drop
    // handler): unlike moveTile(), pushes tiles in the way to the right
    // (cascading) instead of rejecting on overlap.
    Q_INVOKABLE void moveTileWithPush(const QString& tileId, int col, int row);
    Q_INVOKABLE void resizeTile(const QString& tileId, int colSpan, int rowSpan);
    // siteId empty means the active site.
    Q_INVOKABLE void assignCamera(const QString& tileId, const QString& cameraId,
                                  const QString& siteId = {});
    Q_INVOKABLE void clearCamera(const QString& tileId);

    // Called when a camera is deleted. Sweeps every profile on the active
    // site in the database (not just the one currently loaded), then updates
    // the in-memory list too so the visible profile reflects it immediately.
    Q_INVOKABLE void removeTilesForCamera(const QString& cameraId);

    Q_INVOKABLE bool hasCameraAssigned(const QString& cameraId, const QString& siteId = {}) const;
    Q_INVOKABLE QString tileIdAt(int row) const;
    Q_INVOKABLE QVariantMap tileById(const QString& tileId) const;
    Q_INVOKABLE QStringList profileIds() const;
    Q_INVOKABLE QString profileName(const QString& profileId) const;
    // What the profile list shows: the name, and for a layout that mixes
    // sites the site it was made on, "Control room (Head office)".
    Q_INVOKABLE QString profileLabel(const QString& profileId) const;
    Q_INVOKABLE bool isMixedProfile(const QString& profileId) const;
    Q_INVOKABLE QString createProfile(const QString& name);
    Q_INVOKABLE void renameProfile(const QString& profileId, const QString& name);
    Q_INVOKABLE void deleteProfile(const QString& profileId);
    Q_INVOKABLE void assignProfileToSite(const QString& profileId, const QString& siteId);

  signals:
    void activeProfileChanged();
    void activeSiteChanged();
    void tileAdded(const QString& tileId);
    void tileRemoved(const QString& tileId);
    void layoutChanged();

  private:
    void loadTiles();
    bool wouldOverlap(const QString& excludeId, int col, int row, int colSpan, int rowSpan) const;
    int tileIndex(const QString& tileId) const;
    // Grows m_tiles[idx]'s colSpan toward requestedColSpan, cascading a push
    // to any tile(s) blocking it (transitively), clamped to the largest
    // growth that fits within the grid's right edge.
    void growColSpanWithPush(int idx, int requestedColSpan);
    // Pushes tiles blocking [col, row, colSpan, rowSpan] to the right,
    // cascading transitively; excludeIdx is the tile being placed, which is
    // never its own blocker. Returns false without applying anything if any
    // affected tile would be pushed past the grid's right edge.
    bool pushTilesForInsert(int excludeIdx, int col, int row, int colSpan, int rowSpan);

    AppDatabase* m_db;
    QString m_activeProfileId;
    QString m_activeSiteId;
    QList<TileItem> m_tiles;
    std::function<QString(const QString&)> m_siteName;
};
