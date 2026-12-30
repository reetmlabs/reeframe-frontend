// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "SecretStore.h"
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>

static constexpr int kSchemaVersion = 2;

AppDatabase::AppDatabase(QObject* parent) : QObject(parent) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dir);

    m_db = QSqlDatabase::addDatabase("QSQLITE", "reeframe");
    m_db.setDatabaseName(dir + "/app.db");

    if (!m_db.open())
        qFatal("AppDatabase: cannot open app.db: %s", qPrintable(m_db.lastError().text()));

    // Only its owner reads it: while the keychain is out of reach it holds
    // sign-in tokens.
    for (const QString& suffix : {QString(), QStringLiteral("-journal"), QStringLiteral("-wal"),
                                  QStringLiteral("-shm")})
        if (QFile::exists(dir + "/app.db" + suffix))
            QFile::setPermissions(dir + "/app.db" + suffix, QFile::ReadOwner | QFile::WriteOwner);

    createSchema();
    m_secrets = new SecretStore(this, this);
}

AppDatabase::~AppDatabase() {
    m_db.close();
    QSqlDatabase::removeDatabase("reeframe");
}

void AppDatabase::createSchema() {
    exec("PRAGMA foreign_keys = ON");
    // Deleted rows are overwritten, so a token moved to the keychain leaves
    // nothing behind in the file.
    exec("PRAGMA secure_delete = ON");

    // One schema, no upgrade steps: there are no earlier databases to carry
    // forward.
    {
        exec(R"(CREATE TABLE IF NOT EXISTS preferences (
                    key   TEXT PRIMARY KEY,
                    value TEXT NOT NULL
                ))");
        exec(R"(CREATE TABLE IF NOT EXISTS secrets (
                    key   TEXT PRIMARY KEY,
                    value TEXT NOT NULL
                ))");
        exec(R"(CREATE TABLE IF NOT EXISTS sites (
                    id         TEXT PRIMARY KEY,
                    name       TEXT NOT NULL,
                    created_at INTEGER NOT NULL
                ))");
        exec(R"(CREATE TABLE IF NOT EXISTS nodes (
                    id         TEXT PRIMARY KEY,
                    site_id    TEXT NOT NULL REFERENCES sites(id) ON DELETE CASCADE,
                    url        TEXT NOT NULL,
                    created_at INTEGER NOT NULL
                ))");
        exec(R"(CREATE TABLE IF NOT EXISTS node_pins (
                    node_id     TEXT PRIMARY KEY REFERENCES nodes(id) ON DELETE CASCADE,
                    fingerprint TEXT NOT NULL
                ))");
        exec(R"(CREATE TABLE IF NOT EXISTS matrix_profiles (
                    id         TEXT PRIMARY KEY,
                    name       TEXT NOT NULL,
                    layout     TEXT NOT NULL,
                    created_at INTEGER NOT NULL
                ))");
        exec(R"(CREATE TABLE IF NOT EXISTS sessions (
                    node_id    TEXT PRIMARY KEY,
                    token      TEXT NOT NULL,
                    expires_at INTEGER NOT NULL
                ))");
        exec(R"(CREATE TABLE IF NOT EXISTS tile_profiles (
                    id      TEXT PRIMARY KEY,
                    name    TEXT NOT NULL,
                    site_id TEXT NOT NULL
                ))");
        exec(R"(CREATE TABLE IF NOT EXISTS tile_formations (
                    id         TEXT PRIMARY KEY,
                    profile_id TEXT NOT NULL REFERENCES tile_profiles(id) ON DELETE CASCADE,
                    col        INTEGER NOT NULL,
                    row        INTEGER NOT NULL,
                    col_span   INTEGER NOT NULL DEFAULT 1,
                    row_span   INTEGER NOT NULL DEFAULT 1
                ))");
        exec(R"(CREATE TABLE IF NOT EXISTS tile_camera_bindings (
                    profile_id TEXT NOT NULL,
                    tile_id    TEXT NOT NULL REFERENCES tile_formations(id) ON DELETE CASCADE,
                    site_id    TEXT NOT NULL,
                    camera_id  TEXT NOT NULL DEFAULT '',
                    PRIMARY KEY (profile_id, tile_id)
                ))");
        exec(R"(CREATE TABLE IF NOT EXISTS tile_profile_state (
                    profile_id   TEXT PRIMARY KEY REFERENCES tile_profiles(id) ON DELETE CASCADE,
                    grid_columns INTEGER NOT NULL DEFAULT 8,
                    template     TEXT NOT NULL DEFAULT 'custom',
                    saved_layout TEXT NOT NULL DEFAULT ''
                ))");
        exec(R"(CREATE TABLE IF NOT EXISTS profile_matrices (
                    matrix_id   TEXT PRIMARY KEY,
                    profile_id  TEXT NOT NULL REFERENCES tile_profiles(id) ON DELETE CASCADE,
                    position    INTEGER NOT NULL DEFAULT 0,
                    floating    INTEGER NOT NULL DEFAULT 0,
                    x           INTEGER NOT NULL DEFAULT 0,
                    y           INTEGER NOT NULL DEFAULT 0,
                    width       INTEGER NOT NULL DEFAULT 0,
                    height      INTEGER NOT NULL DEFAULT 0,
                    screen      TEXT NOT NULL DEFAULT '',
                    full_screen INTEGER NOT NULL DEFAULT 0,
                    parked      INTEGER NOT NULL DEFAULT 0
                ))");
        // The table came out before parked did: a database from then gets it.
        QSqlQuery(m_db).exec("ALTER TABLE profile_matrices ADD COLUMN parked INTEGER NOT NULL DEFAULT 0");
        exec(R"(CREATE TABLE IF NOT EXISTS profile_site_assignments (
                    profile_id TEXT NOT NULL REFERENCES tile_profiles(id) ON DELETE CASCADE,
                    site_id    TEXT NOT NULL,
                    PRIMARY KEY (profile_id, site_id)
                ))");
    }
}

QList<SiteRecord> AppDatabase::loadSites() const {
    QSqlQuery q(m_db);
    q.exec("SELECT id, name, created_at FROM sites ORDER BY created_at");
    QList<SiteRecord> rows;
    while (q.next())
        rows.append({q.value(0).toString(), q.value(1).toString(), q.value(2).toLongLong()});
    return rows;
}

void AppDatabase::insertSite(const QString& id, const QString& name, qint64 createdAt) {
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO sites (id, name, created_at) VALUES (?, ?, ?)");
    q.addBindValue(id);
    q.addBindValue(name);
    q.addBindValue(createdAt);
    q.exec();
}

void AppDatabase::deleteSite(const QString& id) {
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM sites WHERE id = ?");
    q.addBindValue(id);
    q.exec();
}

QList<NodeRecord> AppDatabase::loadNodes(const QString& siteId) const {
    QSqlQuery q(m_db);
    q.prepare("SELECT id, site_id, url, created_at FROM nodes "
              "WHERE site_id = ? ORDER BY created_at");
    q.addBindValue(siteId);
    q.exec();
    QList<NodeRecord> rows;
    while (q.next())
        rows.append({q.value(0).toString(), q.value(1).toString(), q.value(2).toString(),
                     q.value(3).toLongLong()});
    return rows;
}

void AppDatabase::insertNode(const QString& id, const QString& siteId, const QString& url,
                             qint64 createdAt) {
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO nodes (id, site_id, url, created_at) VALUES (?, ?, ?, ?)");
    q.addBindValue(id);
    q.addBindValue(siteId);
    q.addBindValue(url);
    q.addBindValue(createdAt);
    q.exec();
}

QString AppDatabase::nodePin(const QString& nodeId) const {
    QSqlQuery q(m_db);
    q.prepare("SELECT fingerprint FROM node_pins WHERE node_id = ?");
    q.addBindValue(nodeId);
    q.exec();
    return q.next() ? q.value(0).toString() : QString();
}

void AppDatabase::setNodePin(const QString& nodeId, const QString& fingerprint) {
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO node_pins (node_id, fingerprint) VALUES (?, ?)");
    q.addBindValue(nodeId);
    q.addBindValue(fingerprint);
    q.exec();
}

void AppDatabase::deleteNode(const QString& id) {
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM nodes WHERE id = ?");
    q.addBindValue(id);
    q.exec();
}

QList<MatrixProfileRecord> AppDatabase::loadMatrixProfiles() const {
    QSqlQuery q(m_db);
    q.exec("SELECT id, name, layout, created_at FROM matrix_profiles ORDER BY created_at");
    QList<MatrixProfileRecord> rows;
    while (q.next())
        rows.append({q.value(0).toString(), q.value(1).toString(), q.value(2).toString(),
                     q.value(3).toLongLong()});
    return rows;
}

void AppDatabase::insertMatrixProfile(const QString& id, const QString& name, const QString& layout,
                                      qint64 createdAt) {
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO matrix_profiles (id, name, layout, created_at) VALUES (?, ?, ?, ?)");
    q.addBindValue(id);
    q.addBindValue(name);
    q.addBindValue(layout);
    q.addBindValue(createdAt);
    q.exec();
}

void AppDatabase::updateMatrixProfileLayout(const QString& id, const QString& layout) {
    QSqlQuery q(m_db);
    q.prepare("UPDATE matrix_profiles SET layout = ? WHERE id = ?");
    q.addBindValue(layout);
    q.addBindValue(id);
    q.exec();
}

void AppDatabase::deleteMatrixProfile(const QString& id) {
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM matrix_profiles WHERE id = ?");
    q.addBindValue(id);
    q.exec();
}

QString AppDatabase::preference(const QString& key, const QString& defaultValue) const {
    QSqlQuery q(m_db);
    q.prepare("SELECT value FROM preferences WHERE key = ?");
    q.addBindValue(key);
    q.exec();
    return q.next() ? q.value(0).toString() : defaultValue;
}

void AppDatabase::setPreference(const QString& key, const QString& value) {
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO preferences (key, value) VALUES (?, ?)");
    q.addBindValue(key);
    // A null QString would bind as SQL NULL, which the column refuses.
    q.addBindValue(value.isNull() ? QStringLiteral("") : value);
    q.exec();
}

QHash<QString, QString> AppDatabase::loadSecrets() const {
    QSqlQuery q(m_db);
    q.exec("SELECT key, value FROM secrets");
    QHash<QString, QString> out;
    while (q.next())
        out.insert(q.value(0).toString(), q.value(1).toString());
    return out;
}

void AppDatabase::saveSecret(const QString& key, const QString& value) {
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO secrets (key, value) VALUES (?, ?)");
    q.addBindValue(key);
    q.addBindValue(value);
    q.exec();
}

void AppDatabase::saveSecrets(const QHash<QString, QString>& values) {
    m_db.transaction();
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (it.value().isEmpty())
            deleteSecret(it.key());
        else
            saveSecret(it.key(), it.value());
    }
    m_db.commit();
}

void AppDatabase::deleteSecret(const QString& key) {
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM secrets WHERE key = ?");
    q.addBindValue(key);
    q.exec();
}

void AppDatabase::clearSecrets() { exec("DELETE FROM secrets"); }

void AppDatabase::exec(const QString& sql) {
    QSqlQuery q(m_db);
    if (!q.exec(sql))
        qWarning() << "AppDatabase:" << q.lastError().text();
}

// - Tile profiles -

QList<TileProfileRecord> AppDatabase::loadTileProfilesForSite(const QString& siteId) const {
    QSqlQuery q(m_db);
    q.prepare(R"(
        SELECT id, name, site_id FROM tile_profiles
          WHERE (site_id = ?
                 OR id IN (SELECT profile_id FROM profile_site_assignments WHERE site_id = ?))
            AND id NOT IN (SELECT matrix_id FROM profile_matrices WHERE matrix_id != profile_id)
          ORDER BY rowid
    )");
    q.addBindValue(siteId);
    q.addBindValue(siteId);
    q.exec();
    QList<TileProfileRecord> rows;
    while (q.next())
        rows.append({q.value(0).toString(), q.value(1).toString(), q.value(2).toString()});
    return rows;
}

QList<TileProfileRecord> AppDatabase::loadAllTileProfiles() const {
    QSqlQuery q(m_db);
    q.exec("SELECT id, name, site_id FROM tile_profiles WHERE id NOT IN "
           "(SELECT matrix_id FROM profile_matrices WHERE matrix_id != profile_id) ORDER BY rowid");
    QList<TileProfileRecord> rows;
    while (q.next())
        rows.append({q.value(0).toString(), q.value(1).toString(), q.value(2).toString()});
    return rows;
}

QStringList AppDatabase::profileCameraSiteIds(const QString& profileId) const {
    QSqlQuery q(m_db);
    q.prepare("SELECT DISTINCT site_id FROM tile_camera_bindings "
              "WHERE profile_id = ? AND camera_id != '' ORDER BY site_id");
    q.addBindValue(profileId);
    q.exec();
    QStringList ids;
    while (q.next())
        ids.append(q.value(0).toString());
    return ids;
}

TileProfileRecord AppDatabase::loadTileProfile(const QString& id) const {
    QSqlQuery q(m_db);
    q.prepare("SELECT id, name, site_id FROM tile_profiles WHERE id = ?");
    q.addBindValue(id);
    q.exec();
    if (q.next())
        return {q.value(0).toString(), q.value(1).toString(), q.value(2).toString()};
    return {};
}

void AppDatabase::insertTileProfile(const QString& id, const QString& name, const QString& siteId) {
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO tile_profiles (id, name, site_id) VALUES (?, ?, ?)");
    q.addBindValue(id);
    q.addBindValue(name);
    q.addBindValue(siteId);
    q.exec();
}

void AppDatabase::renameTileProfile(const QString& id, const QString& name) {
    QSqlQuery q(m_db);
    q.prepare("UPDATE tile_profiles SET name = ? WHERE id = ?");
    q.addBindValue(name);
    q.addBindValue(id);
    q.exec();
}

void AppDatabase::deleteTileProfile(const QString& id) {
    QSqlQuery q(m_db);
    // The profile's extra matrices are tile profiles too.
    q.prepare("DELETE FROM tile_profiles WHERE id IN (SELECT matrix_id FROM profile_matrices "
              "WHERE profile_id = ? AND matrix_id != profile_id)");
    q.addBindValue(id);
    q.exec();
    q.prepare("DELETE FROM profile_matrices WHERE matrix_id = ?");
    q.addBindValue(id);
    q.exec();
    q.prepare("DELETE FROM tile_profiles WHERE id = ?");
    q.addBindValue(id);
    q.exec();
}

// - A profile's matrices -

QList<ProfileMatrixRecord> AppDatabase::loadProfileMatrices(const QString& profileId) const {
    QSqlQuery q(m_db);
    q.prepare("SELECT matrix_id, position, floating, x, y, width, height, screen, full_screen, parked "
              "FROM profile_matrices WHERE profile_id = ? ORDER BY position, rowid");
    q.addBindValue(profileId);
    q.exec();
    QList<ProfileMatrixRecord> rows;
    while (q.next()) {
        ProfileMatrixRecord r;
        r.matrixId = q.value(0).toString();
        r.profileId = profileId;
        r.position = q.value(1).toInt();
        r.floating = q.value(2).toBool();
        r.geometry = QRect(q.value(3).toInt(), q.value(4).toInt(), q.value(5).toInt(), q.value(6).toInt());
        r.screen = q.value(7).toString();
        r.fullScreen = q.value(8).toBool();
        r.parked = q.value(9).toBool();
        rows.append(r);
    }
    return rows;
}

void AppDatabase::saveProfileMatrix(const ProfileMatrixRecord& m) {
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO profile_matrices "
              "(matrix_id, profile_id, position, floating, x, y, width, height, screen, full_screen, parked) "
              "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    q.addBindValue(m.matrixId);
    q.addBindValue(m.profileId);
    q.addBindValue(m.position);
    q.addBindValue(m.floating ? 1 : 0);
    q.addBindValue(m.geometry.x());
    q.addBindValue(m.geometry.y());
    q.addBindValue(m.geometry.width());
    q.addBindValue(m.geometry.height());
    q.addBindValue(m.screen);
    q.addBindValue(m.fullScreen ? 1 : 0);
    q.addBindValue(m.parked ? 1 : 0);
    q.exec();
}

void AppDatabase::deleteProfileMatrix(const QString& matrixId) {
    QSqlQuery q(m_db);
    q.prepare("SELECT profile_id FROM profile_matrices WHERE matrix_id = ?");
    q.addBindValue(matrixId);
    q.exec();
    const bool extra = q.next() && q.value(0).toString() != matrixId;
    q.prepare("DELETE FROM profile_matrices WHERE matrix_id = ?");
    q.addBindValue(matrixId);
    q.exec();
    if (extra) {
        q.prepare("DELETE FROM tile_profiles WHERE id = ?");
        q.addBindValue(matrixId);
        q.exec();
    }
}

// - Tile formations -

QList<TileFormationRecord> AppDatabase::loadTileFormations(const QString& profileId) const {
    QSqlQuery q(m_db);
    q.prepare("SELECT id, profile_id, col, row, col_span, row_span "
              "FROM tile_formations WHERE profile_id = ?");
    q.addBindValue(profileId);
    q.exec();
    QList<TileFormationRecord> rows;
    while (q.next())
        rows.append({q.value(0).toString(), q.value(1).toString(),
                     q.value(2).toInt(), q.value(3).toInt(),
                     q.value(4).toInt(), q.value(5).toInt()});
    return rows;
}

void AppDatabase::insertTileFormation(const QString& id, const QString& profileId,
                                       int col, int row, int colSpan, int rowSpan) {
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO tile_formations (id, profile_id, col, row, col_span, row_span) "
              "VALUES (?, ?, ?, ?, ?, ?)");
    q.addBindValue(id);
    q.addBindValue(profileId);
    q.addBindValue(col);
    q.addBindValue(row);
    q.addBindValue(colSpan);
    q.addBindValue(rowSpan);
    q.exec();
}

void AppDatabase::updateTileFormation(const QString& id, int col, int row, int colSpan, int rowSpan) {
    QSqlQuery q(m_db);
    q.prepare("UPDATE tile_formations SET col = ?, row = ?, col_span = ?, row_span = ? WHERE id = ?");
    q.addBindValue(col);
    q.addBindValue(row);
    q.addBindValue(colSpan);
    q.addBindValue(rowSpan);
    q.addBindValue(id);
    q.exec();
}

void AppDatabase::deleteTileFormation(const QString& id) {
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM tile_formations WHERE id = ?");
    q.addBindValue(id);
    q.exec();
}

// - Camera bindings -

QList<TileCameraBindingRecord> AppDatabase::loadTileCameraBindings(const QString& profileId) const {
    QSqlQuery q(m_db);
    q.prepare("SELECT profile_id, tile_id, site_id, camera_id "
              "FROM tile_camera_bindings WHERE profile_id = ?");
    q.addBindValue(profileId);
    q.exec();
    QList<TileCameraBindingRecord> rows;
    while (q.next())
        rows.append({q.value(0).toString(), q.value(1).toString(),
                     q.value(2).toString(), q.value(3).toString()});
    return rows;
}

void AppDatabase::upsertTileCameraBinding(const QString& profileId, const QString& tileId,
                                           const QString& siteId, const QString& cameraId) {
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO tile_camera_bindings "
              "(profile_id, tile_id, site_id, camera_id) VALUES (?, ?, ?, ?)");
    q.addBindValue(profileId);
    q.addBindValue(tileId);
    q.addBindValue(siteId);
    q.addBindValue(cameraId);
    q.exec();
}

void AppDatabase::deleteTileFormationsForCamera(const QString& siteId, const QString& cameraId) {
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM tile_formations WHERE id IN "
              "(SELECT tile_id FROM tile_camera_bindings WHERE site_id = ? AND camera_id = ?)");
    q.addBindValue(siteId);
    q.addBindValue(cameraId);
    q.exec();
}

// - Profile–site assignments -

void AppDatabase::insertProfileSiteAssignment(const QString& profileId, const QString& siteId) {
    QSqlQuery q(m_db);
    q.prepare("INSERT OR IGNORE INTO profile_site_assignments (profile_id, site_id) VALUES (?, ?)");
    q.addBindValue(profileId);
    q.addBindValue(siteId);
    q.exec();
}

QStringList AppDatabase::profileSiteAssignments(const QString& profileId) const {
    QSqlQuery q(m_db);
    q.prepare("SELECT site_id FROM profile_site_assignments WHERE profile_id = ? ORDER BY site_id");
    q.addBindValue(profileId);
    q.exec();
    QStringList sites;
    while (q.next())
        sites << q.value(0).toString();
    return sites;
}

void AppDatabase::deleteProfileSiteAssignments(const QString& profileId) {
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM profile_site_assignments WHERE profile_id = ?");
    q.addBindValue(profileId);
    q.exec();
}

TileProfileState AppDatabase::loadTileProfileState(const QString& profileId) const {
    QSqlQuery q(m_db);
    q.prepare("SELECT grid_columns, template, saved_layout FROM tile_profile_state "
              "WHERE profile_id = ?");
    q.addBindValue(profileId);
    q.exec();
    TileProfileState state;
    if (q.next()) {
        state.columns = q.value(0).toInt();
        state.templateId = q.value(1).toString();
        state.savedLayout = q.value(2).toString();
    }
    return state;
}

void AppDatabase::saveTileProfileState(const QString& profileId, const TileProfileState& state) {
    QSqlQuery q(m_db);
    q.prepare("INSERT OR REPLACE INTO tile_profile_state "
              "(profile_id, grid_columns, template, saved_layout) VALUES (?, ?, ?, ?)");
    q.addBindValue(profileId);
    q.addBindValue(state.columns);
    q.addBindValue(state.templateId);
    q.addBindValue(state.savedLayout);
    q.exec();
}
