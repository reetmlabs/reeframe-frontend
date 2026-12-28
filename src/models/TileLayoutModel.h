// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QtQml/qqmlregistration.h>
#include "AppDatabase.h"
#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QJsonObject>
#include <QVariantMap>
#include <functional>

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
    // The loaded profile's grid: its columns, and its rows when a template
    // fixes them (0 for a custom layout, which grows downwards).
    Q_PROPERTY(int columns READ columns NOTIFY layoutChanged)
    Q_PROPERTY(int rows READ rows NOTIFY layoutChanged)
    // "custom", or one of templates(): "1", "2x2" ... "2+8".
    Q_PROPERTY(QString templateId READ templateId NOTIFY layoutChanged)
    // The loaded layout differs from its last Save.
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)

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

    int columns() const { return m_state.columns; }
    int rows() const;
    QString templateId() const { return m_state.templateId; }
    bool dirty() const { return m_dirty; }

    struct Slot {
        int col = 0;
        int row = 0;
        int colSpan = 1;
        int rowSpan = 1;
    };
    struct Template {
        QString id;
        QString label;
        int columns = 1;
        int rows = 1;
        QList<Slot> cells;
    };
    // 1, 2x2, 3x3, 4x4, 5x5, 1+5, 1+7, 2+8; "custom" is the free 8-column grid.
    static QList<Template> templates();
    static Template templateFor(const QString& id);
    static constexpr int kCustomColumns = 8;

    // Lays the cameras out on the template's cells in reading order; the
    // ones that don't fit leave the layout. Returns how many left.
    Q_INVOKABLE int applyTemplate(const QString& id);
    // Keeps the loaded layout as the profile's saved one.
    Q_INVOKABLE void save();
    // Puts the loaded profile back to its last Save.
    Q_INVOKABLE void revert();
    // A new profile on the active site with the loaded layout, which then
    // goes back to its own last Save; the new profile is loaded.
    Q_INVOKABLE QString saveAs(const QString& name);
    Q_INVOKABLE QString duplicateProfile(const QString& profileId, const QString& name);
    // Shared: assigned to sites other than the one it was made on.
    Q_INVOKABLE bool isSharedProfile(const QString& profileId) const;
    Q_INVOKABLE void makePersonal(const QString& profileId);
    // The site a profile was made on.
    Q_INVOKABLE QString profileSiteId(const QString& profileId) const;
    // A profile other than the loaded one differs from its last Save.
    Q_INVOKABLE bool profileDirty(const QString& profileId) const;

    // Shows one matrix of a profile without the profile list's checks: the
    // models of a profile's extra matrices use this.
    void showMatrix(const QString& siteId, const QString& matrixId);
    // The profile's extra matrices, in order.
    QStringList extraMatrixIds(const QString& profileId) const;

    Q_INVOKABLE QString addTile();
    Q_INVOKABLE void removeTile(const QString& tileId);
    Q_INVOKABLE void moveTile(const QString& tileId, int col, int row);
    // A drop in edit mode: onto another tile's corner swaps their cameras,
    // anywhere else moves the tile.
    Q_INVOKABLE void moveOrSwap(const QString& tileId, int col, int row);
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
    void dirtyChanged();
    // Profiles were added, removed, renamed or shared.
    void profilesChanged();

  private:
    void loadTiles();
    // The layout as JSON, without tile ids: what Save keeps and dirty compares.
    static QString serialize(const TileProfileState& state, QList<TileItem> tiles);
    QString serialize() const { return serialize(m_state, m_tiles); }
    QString storedLayout(const QString& profileId) const;
    // Replaces the loaded profile's tiles in the database and the model.
    void replaceTiles(const QList<TileItem>& tiles);
    void copyProfile(const QString& fromLayout, const QString& toProfileId);
    // Gives toProfileId copies of fromProfileId's extra matrices as they are
    // now, and the same window places.
    void copyMatrices(const QString& fromProfileId, const QString& toProfileId);
    // Puts a matrix that is not loaded back to its last Save.
    void revertStored(const QString& matrixId);
    static QList<TileItem> tilesOf(const QJsonObject& layout);
    void updateDirty();
    void onEdited();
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
    TileProfileState m_state;
    bool m_dirty = false;
    std::function<QString(const QString&)> m_siteName;
};
