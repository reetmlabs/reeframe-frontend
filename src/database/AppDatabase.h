// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QHash>
#include <QList>
#include <QObject>
#include <QRect>
#include <QSqlDatabase>
#include <QString>

struct SiteRecord {
    QString id;
    QString name;
    qint64 createdAt;
};

struct NodeRecord {
    QString id;
    QString siteId;
    QString url;
    qint64 createdAt;
};

struct MatrixProfileRecord {
    QString id;
    QString name;
    QString layout; // JSON blob
    qint64 createdAt;
};

struct TileProfileRecord {
    QString id;
    QString name;
    QString siteId;
};

struct TileFormationRecord {
    QString id;
    QString profileId;
    int col = 0;
    int row = 0;
    int colSpan = 1;
    int rowSpan = 1;
};

struct TileCameraBindingRecord {
    QString profileId;
    QString tileId;
    QString siteId;
    QString cameraId;
};

// How a profile's grid is laid out, and its layout at the last Save
// (TileLayoutModel's JSON). An empty savedLayout means never saved.
struct TileProfileState {
    int columns = 8;
    QString templateId = QStringLiteral("custom");
    QString savedLayout;
};

// One matrix of a profile and its window. The profile's own matrix has
// matrixId == profileId; each extra one is a tile profile of its own that the
// profile lists hide. A floating matrix keeps its window's place: geometry
// (empty until the window first shows) and the screen's name.
struct ProfileMatrixRecord {
    QString matrixId;
    QString profileId;
    int position = 0;
    bool floating = false;
    QRect geometry;
    QString screen;
    bool fullScreen = false;
    // Floating, with its window closed: still in the profile, not shown.
    bool parked = false;
};

class SecretStore;

class AppDatabase : public QObject {
    Q_OBJECT
  public:
    explicit AppDatabase(QObject* parent = nullptr);
    ~AppDatabase();

    QList<SiteRecord> loadSites() const;
    void insertSite(const QString& id, const QString& name, qint64 createdAt);
    void deleteSite(const QString& id); // cascades to nodes

    QList<NodeRecord> loadNodes(const QString& siteId) const;
    void insertNode(const QString& id, const QString& siteId, const QString& url, qint64 createdAt);
    void deleteNode(const QString& id);
    // The certificate fingerprint a node is trusted by, or "".
    QString nodePin(const QString& nodeId) const;
    void setNodePin(const QString& nodeId, const QString& fingerprint);

    QList<MatrixProfileRecord> loadMatrixProfiles() const;
    void insertMatrixProfile(const QString& id, const QString& name, const QString& layout,
                             qint64 createdAt);
    void updateMatrixProfileLayout(const QString& id, const QString& layout);
    void deleteMatrixProfile(const QString& id);

    // - Tile profiles -
    QList<TileProfileRecord> loadTileProfilesForSite(const QString& siteId) const;
    TileProfileRecord loadTileProfile(const QString& id) const;
    QList<TileProfileRecord> loadAllTileProfiles() const;
    // The sites whose cameras the profile's tiles show.
    QStringList profileCameraSiteIds(const QString& profileId) const;
    void insertTileProfile(const QString& id, const QString& name, const QString& siteId);
    void renameTileProfile(const QString& id, const QString& name);
    void deleteTileProfile(const QString& id); // cascades to formations + assignments

    // - Tile formations -
    QList<TileFormationRecord> loadTileFormations(const QString& profileId) const;
    void insertTileFormation(const QString& id, const QString& profileId,
                             int col, int row, int colSpan, int rowSpan);
    void updateTileFormation(const QString& id, int col, int row, int colSpan, int rowSpan);
    void deleteTileFormation(const QString& id); // cascades to camera bindings

    // - Camera bindings -
    // A tile shows one camera of one site.
    QList<TileCameraBindingRecord> loadTileCameraBindings(const QString& profileId) const;
    void upsertTileCameraBinding(const QString& profileId, const QString& tileId,
                                  const QString& siteId, const QString& cameraId);

    // Deletes every tile formation bound to cameraId on siteId, across all
    // profiles (not just whichever one is currently loaded into
    // TileLayoutModel). Cascades to their camera bindings via FK.
    void deleteTileFormationsForCamera(const QString& siteId, const QString& cameraId);

    // - Profile–site assignments -
    void insertProfileSiteAssignment(const QString& profileId, const QString& siteId);
    QStringList profileSiteAssignments(const QString& profileId) const;
    void deleteProfileSiteAssignments(const QString& profileId);

    // - A profile's matrices and their windows -
    // In position order; the profile's own matrix only once it has a row.
    QList<ProfileMatrixRecord> loadProfileMatrices(const QString& profileId) const;
    void saveProfileMatrix(const ProfileMatrixRecord& matrix);
    // An extra matrix goes with its tiles; the profile's own keeps them.
    void deleteProfileMatrix(const QString& matrixId);

    // - Profile grid and saved layout -
    TileProfileState loadTileProfileState(const QString& profileId) const;
    void saveTileProfileState(const QString& profileId, const TileProfileState& state);

    QString preference(const QString& key, const QString& defaultValue = {}) const;
    void setPreference(const QString& key, const QString& value);

    // Secrets while the system keychain is out of reach; see SecretStore.
    SecretStore* secrets() const { return m_secrets; }
    QHash<QString, QString> loadSecrets() const;
    void saveSecret(const QString& key, const QString& value);
    // Saves several secrets in one transaction; an empty value deletes.
    void saveSecrets(const QHash<QString, QString>& values);
    void deleteSecret(const QString& key);
    void clearSecrets();

  private:
    void createSchema();
    void exec(const QString& sql);

    QSqlDatabase m_db;
    SecretStore* m_secrets = nullptr;
};
