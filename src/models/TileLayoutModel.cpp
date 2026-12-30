// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "TileLayoutModel.h"
#include "AppDatabase.h"
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <tuple>
#include <QSet>
#include <QUuid>
#include <QtAlgorithms>

TileLayoutModel::TileLayoutModel(AppDatabase* db, QObject* parent)
    : QAbstractListModel(parent), m_db(db) {}

int TileLayoutModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_tiles.size();
}

QVariant TileLayoutModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_tiles.size())
        return {};
    const TileItem& t = m_tiles[index.row()];
    switch (role) {
    case TileIdRole:      return t.id;
    case TileColRole:     return t.col;
    case TileRowRole:     return t.row;
    case TileColSpanRole: return t.colSpan;
    case TileRowSpanRole: return t.rowSpan;
    case TileCameraIdRole: return t.cameraId;
    case TileSiteIdRole:  return t.siteId;
    }
    return {};
}

QHash<int, QByteArray> TileLayoutModel::roleNames() const {
    return {
        {TileIdRole,       "tileId"},
        {TileColRole,      "tileCol"},
        {TileRowRole,      "tileRow"},
        {TileColSpanRole,  "tileColSpan"},
        {TileRowSpanRole,  "tileRowSpan"},
        {TileCameraIdRole, "tileCameraId"},
        {TileSiteIdRole,   "tileSiteId"},
    };
}

int TileLayoutModel::maxOccupiedRow() const {
    int max = -1;
    for (const TileItem& t : m_tiles)
        max = qMax(max, t.row + t.rowSpan - 1);
    return max;
}

QStringList TileLayoutModel::assignedCameraIds() const {
    QStringList ids;
    for (const TileItem& t : m_tiles)
        if (!t.cameraId.isEmpty() && t.siteId == m_activeSiteId)
            ids.append(t.cameraId);
    return ids;
}

QStringList TileLayoutModel::siteIds() const {
    QStringList ids;
    for (const TileItem& t : m_tiles)
        if (!t.cameraId.isEmpty() && !t.siteId.isEmpty() && !ids.contains(t.siteId))
            ids.append(t.siteId);
    return ids;
}

void TileLayoutModel::setActiveProfileId(const QString& id) {
    if (m_activeProfileId == id)
        return;
    m_activeProfileId = id;
    loadTiles();
    emit activeProfileChanged();
}

void TileLayoutModel::setActiveSiteId(const QString& id) {
    if (m_activeSiteId == id)
        return;
    m_activeSiteId = id;
    if (!m_activeProfileId.isEmpty() && !profileIds().contains(m_activeProfileId))
        m_activeProfileId.clear();
    if (!m_activeSiteId.isEmpty()) {
        // A site opens one of its own layouts, never only another site's
        // mixed one; a site without any gets its own Default.
        const auto own = m_db->loadTileProfilesForSite(m_activeSiteId);
        if (own.isEmpty()) {
            m_activeProfileId = createProfile("Default");
        } else if (m_activeProfileId.isEmpty()) {
            m_activeProfileId = own.first().id;
        }
    }
    loadTiles();
    emit activeSiteChanged();
    emit activeProfileChanged();
}

void TileLayoutModel::showMatrix(const QString& siteId, const QString& matrixId) {
    m_activeSiteId = siteId;
    m_activeProfileId = matrixId;
    loadTiles();
    emit activeSiteChanged();
    emit activeProfileChanged();
}

QStringList TileLayoutModel::extraMatrixIds(const QString& profileId) const {
    QStringList ids;
    for (const ProfileMatrixRecord& m : m_db->loadProfileMatrices(profileId))
        if (m.matrixId != profileId)
            ids.append(m.matrixId);
    return ids;
}

void TileLayoutModel::loadTiles() {
    beginResetModel();
    m_tiles.clear();
    m_state = m_activeProfileId.isEmpty() ? TileProfileState()
                                          : m_db->loadTileProfileState(m_activeProfileId);

    if (!m_activeProfileId.isEmpty()) {
        const auto formations = m_db->loadTileFormations(m_activeProfileId);
        QHash<QString, TileCameraBindingRecord> bindingByTile;
        for (const TileCameraBindingRecord& b : m_db->loadTileCameraBindings(m_activeProfileId))
            bindingByTile.insert(b.tileId, b);

        for (const TileFormationRecord& f : formations) {
            const TileCameraBindingRecord b = bindingByTile.value(f.id);
            m_tiles.append({f.id, f.col, f.row, f.colSpan, f.rowSpan, b.cameraId, b.siteId});
        }
    }

    // A profile never saved starts out saved as it is.
    if (!m_activeProfileId.isEmpty() && m_state.savedLayout.isEmpty()) {
        m_state.savedLayout = serialize();
        m_db->saveTileProfileState(m_activeProfileId, m_state);
    }
    endResetModel();
    emit layoutChanged();
    updateDirty();
}

// - Tile CRUD -

QString TileLayoutModel::addTile() {
    if (m_activeProfileId.isEmpty())
        return {};

    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);

    int newRow = 0;
    for (const TileItem& t : m_tiles)
        newRow = qMax(newRow, t.row + t.rowSpan);

    const int span = qMin(2, m_state.columns);
    m_db->insertTileFormation(id, m_activeProfileId, 0, newRow, span, span);

    beginInsertRows({}, m_tiles.size(), m_tiles.size());
    m_tiles.append({id, 0, newRow, span, span, {}});
    endInsertRows();

    emit tileAdded(id);
    onEdited();
    return id;
}

void TileLayoutModel::removeTile(const QString& tileId) {
    const int idx = tileIndex(tileId);
    if (idx < 0)
        return;

    m_db->deleteTileFormation(tileId); // cascades camera bindings via FK

    beginRemoveRows({}, idx, idx);
    m_tiles.removeAt(idx);
    endRemoveRows();

    emit tileRemoved(tileId);
    onEdited();
}

void TileLayoutModel::moveTile(const QString& tileId, int col, int row) {
    const int idx = tileIndex(tileId);
    if (idx < 0)
        return;

    col = qMax(0, qMin(col, m_state.columns - 1));
    row = qMax(0, row);

    const TileItem& t = m_tiles[idx];
    const int colSpan = qMin(t.colSpan, m_state.columns - col);

    if (wouldOverlap(tileId, col, row, colSpan, t.rowSpan))
        return;

    m_db->updateTileFormation(tileId, col, row, colSpan, t.rowSpan);
    m_tiles[idx].col = col;
    m_tiles[idx].row = row;
    m_tiles[idx].colSpan = colSpan;

    const QModelIndex mi = index(idx);
    emit dataChanged(mi, mi, {TileColRole, TileRowRole, TileColSpanRole});
    onEdited();
}

void TileLayoutModel::moveOrSwap(const QString& tileId, int col, int row) {
    const int idx = tileIndex(tileId);
    if (idx < 0)
        return;
    for (int other = 0; other < m_tiles.size(); ++other) {
        const TileItem& t = m_tiles.at(other);
        if (other == idx || t.col != col || t.row != row)
            continue;
        const TileItem mine = m_tiles.at(idx);
        // An empty tile takes the binding of an empty site: just move it over.
        for (const auto& [target, from] : {std::pair{idx, t}, std::pair{other, mine}}) {
            TileItem& dest = m_tiles[target];
            dest.cameraId = from.cameraId;
            dest.siteId = from.siteId;
            if (dest.siteId.isEmpty())
                m_db->upsertTileCameraBinding(m_activeProfileId, dest.id, m_activeSiteId, {});
            else
                m_db->upsertTileCameraBinding(m_activeProfileId, dest.id, dest.siteId,
                                              dest.cameraId);
            emit dataChanged(index(target), index(target), {TileCameraIdRole, TileSiteIdRole});
        }
        onEdited();
        return;
    }
    moveTile(tileId, col, row);
}

void TileLayoutModel::moveTileWithPush(const QString& tileId, int col, int row) {
    const int idx = tileIndex(tileId);
    if (idx < 0)
        return;

    col = qMax(0, qMin(col, m_state.columns - 1));
    row = qMax(0, row);

    const TileItem& t = m_tiles[idx];
    const int colSpan = qMin(t.colSpan, m_state.columns - col);

    if (!pushTilesForInsert(idx, col, row, colSpan, t.rowSpan))
        return; // no room even after cascading; tile stays at addTile()'s spot

    m_db->updateTileFormation(tileId, col, row, colSpan, t.rowSpan);
    m_tiles[idx].col = col;
    m_tiles[idx].row = row;
    m_tiles[idx].colSpan = colSpan;

    const QModelIndex mi = index(idx);
    emit dataChanged(mi, mi, {TileColRole, TileRowRole, TileColSpanRole});
    onEdited();
}

bool TileLayoutModel::pushTilesForInsert(int excludeIdx, int col, int row, int colSpan,
                                          int rowSpan) {
    QSet<int> affected;
    bool changed = true;
    while (changed) {
        changed = false;
        for (int i = 0; i < m_tiles.size(); ++i) {
            if (i == excludeIdx || affected.contains(i))
                continue;
            const TileItem& t = m_tiles[i];

            const bool blockedByInsert = t.row < row + rowSpan && row < t.row + t.rowSpan &&
                                         t.col < col + colSpan && col < t.col + t.colSpan;

            bool blockedByPushed = false;
            for (int a : std::as_const(affected)) {
                const TileItem& p = m_tiles[a];
                const int pushedCol = p.col + colSpan;
                if (t.row < p.row + p.rowSpan && p.row < t.row + t.rowSpan &&
                    t.col < pushedCol + p.colSpan && pushedCol < t.col + t.colSpan) {
                    blockedByPushed = true;
                    break;
                }
            }

            if (blockedByInsert || blockedByPushed) {
                affected.insert(i);
                changed = true;
            }
        }
    }

    // Insertion is all-or-nothing. Unlike a resize's growth, there's no
    // meaningful "insert with less width" fallback, so refuse outright if
    // any affected tile can't be pushed the full amount.
    for (int a : std::as_const(affected)) {
        const TileItem& t = m_tiles[a];
        if (t.col + colSpan + t.colSpan > m_state.columns)
            return false;
    }

    for (int a : std::as_const(affected)) {
        m_tiles[a].col += colSpan;
        const TileItem& t = m_tiles[a];
        m_db->updateTileFormation(t.id, t.col, t.row, t.colSpan, t.rowSpan);
        emit dataChanged(index(a), index(a), {TileColRole});
    }
    if (!affected.isEmpty())
        onEdited();
    return true;
}

void TileLayoutModel::resizeTile(const QString& tileId, int colSpan, int rowSpan) {
    const int idx = tileIndex(tileId);
    if (idx < 0)
        return;

    const TileItem& t = m_tiles[idx];
    colSpan = qBound(1, colSpan, m_state.columns - t.col);
    rowSpan = qMax(1, rowSpan);

    // Widening alone pushes anything in the way to the right (see
    // growColSpanWithPush) instead of rejecting outright. Growing taller
    // keeps the plain reject-on-overlap behavior below, since nothing
    // needs a vertical push.
    if (colSpan > t.colSpan && rowSpan <= t.rowSpan) {
        growColSpanWithPush(idx, colSpan);
        return;
    }

    if (wouldOverlap(tileId, t.col, t.row, colSpan, rowSpan))
        return;

    m_db->updateTileFormation(tileId, t.col, t.row, colSpan, rowSpan);
    m_tiles[idx].colSpan = colSpan;
    m_tiles[idx].rowSpan = rowSpan;

    const QModelIndex mi = index(idx);
    emit dataChanged(mi, mi, {TileColSpanRole, TileRowSpanRole});
    onEdited();
}

void TileLayoutModel::growColSpanWithPush(int idx, int requestedColSpan) {
    const TileItem original = m_tiles[idx];
    int delta = requestedColSpan - original.colSpan;
    if (delta <= 0)
        return;

    // Find the largest delta (<= requested) that fits once every tile it
    // would transitively push is accounted for, shrinking delta and
    // rechecking until stable.
    QSet<int> affected;
    while (delta > 0) {
        QSet<int> candidate;
        bool changed = true;
        while (changed) {
            changed = false;
            for (int i = 0; i < m_tiles.size(); ++i) {
                if (i == idx || candidate.contains(i))
                    continue;
                const TileItem& t = m_tiles[i];

                const bool blockedByResize =
                    t.row < original.row + original.rowSpan &&
                    original.row < t.row + t.rowSpan &&
                    t.col < original.col + original.colSpan + delta &&
                    original.col < t.col + t.colSpan;

                bool blockedByPushed = false;
                for (int a : std::as_const(candidate)) {
                    const TileItem& p = m_tiles[a];
                    const int pushedCol = p.col + delta;
                    if (t.row < p.row + p.rowSpan && p.row < t.row + t.rowSpan &&
                        t.col < pushedCol + p.colSpan && pushedCol < t.col + t.colSpan) {
                        blockedByPushed = true;
                        break;
                    }
                }

                if (blockedByResize || blockedByPushed) {
                    candidate.insert(i);
                    changed = true;
                }
            }
        }

        int maxDelta = m_state.columns - original.col - original.colSpan;
        for (int a : std::as_const(candidate))
            maxDelta = qMin(maxDelta, m_state.columns - m_tiles[a].col - m_tiles[a].colSpan);

        if (maxDelta >= delta) {
            affected = candidate;
            break;
        }
        if (maxDelta <= 0)
            return; // no room to grow at all
        delta = maxDelta;
    }

    m_tiles[idx].colSpan = original.colSpan + delta;
    m_db->updateTileFormation(original.id, original.col, original.row, m_tiles[idx].colSpan,
                              original.rowSpan);
    emit dataChanged(index(idx), index(idx), {TileColSpanRole});

    for (int a : std::as_const(affected)) {
        m_tiles[a].col += delta;
        const TileItem& t = m_tiles[a];
        m_db->updateTileFormation(t.id, t.col, t.row, t.colSpan, t.rowSpan);
        emit dataChanged(index(a), index(a), {TileColRole});
    }
    onEdited();
}

void TileLayoutModel::assignCamera(const QString& tileId, const QString& cameraId,
                                   const QString& siteId) {
    const int idx = tileIndex(tileId);
    const QString site = siteId.isEmpty() ? m_activeSiteId : siteId;
    if (idx < 0 || m_activeProfileId.isEmpty() || site.isEmpty())
        return;

    m_db->upsertTileCameraBinding(m_activeProfileId, tileId, site, cameraId);
    m_tiles[idx].cameraId = cameraId;
    m_tiles[idx].siteId = site;

    const QModelIndex mi = index(idx);
    emit dataChanged(mi, mi, {TileCameraIdRole, TileSiteIdRole});
    onEdited();
}

void TileLayoutModel::clearCamera(const QString& tileId) {
    assignCamera(tileId, {});
}

void TileLayoutModel::removeTilesForCamera(const QString& cameraId) {
    if (cameraId.isEmpty())
        return;

    // Sweeps every profile on the site, including ones not currently
    // loaded into m_tiles.
    m_db->deleteTileFormationsForCamera(m_activeSiteId, cameraId);

    // Iterate backwards so removeAt() doesn't invalidate indices still
    // to be checked, and so the active profile's own view of m_tiles
    // matches what the sweep above just did to the database.
    for (int i = m_tiles.size() - 1; i >= 0; --i) {
        if (m_tiles.at(i).cameraId != cameraId || m_tiles.at(i).siteId != m_activeSiteId)
            continue;
        const QString tileId = m_tiles.at(i).id;
        beginRemoveRows({}, i, i);
        m_tiles.removeAt(i);
        endRemoveRows();
        emit tileRemoved(tileId);
    }
    onEdited();
}

// - Profile management -

bool TileLayoutModel::hasCameraAssigned(const QString& cameraId, const QString& siteId) const {
    if (cameraId.isEmpty())
        return false;
    const QString site = siteId.isEmpty() ? m_activeSiteId : siteId;
    for (const TileItem& t : m_tiles)
        if (t.cameraId == cameraId && t.siteId == site)
            return true;
    return false;
}

QString TileLayoutModel::tileIdAt(int row) const {
    if (row < 0 || row >= m_tiles.size())
        return {};
    return m_tiles.at(row).id;
}

QVariantMap TileLayoutModel::tileById(const QString& tileId) const {
    const int idx = tileIndex(tileId);
    if (idx < 0)
        return {};
    const TileItem& t = m_tiles.at(idx);
    return {
        {"col", t.col},
        {"row", t.row},
        {"colSpan", t.colSpan},
        {"rowSpan", t.rowSpan},
        {"cameraId", t.cameraId},
        {"siteId", t.siteId},
    };
}

QStringList TileLayoutModel::profileIds() const {
    if (m_activeSiteId.isEmpty())
        return {};
    QStringList ids;
    for (const TileProfileRecord& p : m_db->loadTileProfilesForSite(m_activeSiteId))
        ids.append(p.id);
    // Layouts that mix sites are listed on every site, after its own.
    for (const TileProfileRecord& p : m_db->loadAllTileProfiles())
        if (!ids.contains(p.id) && isMixedProfile(p.id))
            ids.append(p.id);
    return ids;
}

QString TileLayoutModel::profileName(const QString& profileId) const {
    return m_db->loadTileProfile(profileId).name;
}

bool TileLayoutModel::isMixedProfile(const QString& profileId) const {
    return m_db->profileCameraSiteIds(profileId).size() > 1;
}

QString TileLayoutModel::profileLabel(const QString& profileId) const {
    const TileProfileRecord p = m_db->loadTileProfile(profileId);
    if (!isMixedProfile(profileId))
        return p.name;
    const QString site = m_siteName ? m_siteName(p.siteId) : QString();
    return site.isEmpty() ? p.name : tr("%1 (%2)").arg(p.name, site);
}

QString TileLayoutModel::createProfile(const QString& name) {
    if (m_activeSiteId.isEmpty())
        return {};
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_db->insertTileProfile(id, name, m_activeSiteId);
    emit profilesChanged();
    return id;
}

void TileLayoutModel::renameProfile(const QString& profileId, const QString& name) {
    m_db->renameTileProfile(profileId, name);
    emit profilesChanged();
    if (profileId == m_activeProfileId)
        emit activeProfileChanged();
}

void TileLayoutModel::deleteProfile(const QString& profileId) {
    m_db->deleteTileProfile(profileId); // cascades formations + site assignments
    emit profilesChanged();
    if (profileId == m_activeProfileId) {
        m_activeProfileId.clear();
        loadTiles();
        emit activeProfileChanged();
    }
}

void TileLayoutModel::assignProfileToSite(const QString& profileId, const QString& siteId) {
    m_db->insertProfileSiteAssignment(profileId, siteId);
    emit profilesChanged();
}

bool TileLayoutModel::isSharedProfile(const QString& profileId) const {
    const QString home = profileSiteId(profileId);
    const QStringList sites = m_db->profileSiteAssignments(profileId);
    return std::any_of(sites.cbegin(), sites.cend(),
                       [&](const QString& site) { return site != home; });
}

void TileLayoutModel::makePersonal(const QString& profileId) {
    m_db->deleteProfileSiteAssignments(profileId);
    emit profilesChanged();
}

QString TileLayoutModel::profileSiteId(const QString& profileId) const {
    return m_db->loadTileProfile(profileId).siteId;
}

// - Grid templates -

QList<TileLayoutModel::Template> TileLayoutModel::templates() {
    auto square = [](int n) {
        Template t{QStringLiteral("%1x%1").arg(n), QStringLiteral("%1×%1").arg(n), n, n, {}};
        for (int r = 0; r < n; ++r)
            for (int c = 0; c < n; ++c)
                t.cells.append({c, r, 1, 1});
        return t;
    };
    // One big tile top left and small ones round it on an n x n grid.
    auto bigAndSmall = [](const QString& id, int n) {
        Template t{id, id, n, n, {{0, 0, n - 1, n - 1}}};
        for (int r = 0; r < n - 1; ++r)
            t.cells.append({n - 1, r, 1, 1});
        for (int c = 0; c < n; ++c)
            t.cells.append({c, n - 1, 1, 1});
        return t;
    };
    Template one{QStringLiteral("1"), QStringLiteral("1"), 1, 1, {{0, 0, 1, 1}}};
    Template twoEight{QStringLiteral("2+8"), QStringLiteral("2+8"), 4, 4,
                      {{0, 0, 2, 2}, {2, 0, 2, 2}}};
    for (int r = 2; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            twoEight.cells.append({c, r, 1, 1});
    return {one,      square(2), square(3), square(4), square(5), bigAndSmall("1+5", 3),
            bigAndSmall("1+7", 4), twoEight};
}

TileLayoutModel::Template TileLayoutModel::templateFor(const QString& id) {
    for (const Template& t : templates())
        if (t.id == id)
            return t;
    return {QStringLiteral("custom"), tr("Custom"), kCustomColumns, 0, {}};
}

int TileLayoutModel::rows() const {
    return m_state.templateId == QLatin1String("custom") ? 0 : templateFor(m_state.templateId).rows;
}

int TileLayoutModel::applyTemplate(const QString& id) {
    if (m_activeProfileId.isEmpty())
        return 0;
    if (id == QLatin1String("custom")) {
        // The free grid keeps every tile where it is, on 8 columns.
        m_state.templateId = id;
        m_state.columns = kCustomColumns;
        m_db->saveTileProfileState(m_activeProfileId, m_state);
        emit layoutChanged();
        updateDirty();
        return 0;
    }
    const Template t = templateFor(id);
    if (t.cells.isEmpty())
        return 0;
    // Cameras in reading order onto the slots, in order.
    QList<TileItem> cameras;
    for (const TileItem& tile : std::as_const(m_tiles))
        if (!tile.cameraId.isEmpty())
            cameras.append(tile);
    std::stable_sort(cameras.begin(), cameras.end(), [](const TileItem& a, const TileItem& b) {
        return std::tie(a.row, a.col) < std::tie(b.row, b.col);
    });
    QList<TileItem> laid;
    for (int i = 0; i < t.cells.size(); ++i) {
        const Slot& slot = t.cells.at(i);
        TileItem tile{{}, slot.col, slot.row, slot.colSpan, slot.rowSpan, {}, {}};
        if (i < cameras.size()) {
            tile.cameraId = cameras.at(i).cameraId;
            tile.siteId = cameras.at(i).siteId;
        }
        laid.append(tile);
    }
    m_state.templateId = t.id;
    m_state.columns = t.columns;
    m_db->saveTileProfileState(m_activeProfileId, m_state);
    replaceTiles(laid);
    return std::max<int>(0, cameras.size() - t.cells.size());
}

// - Saving -

QString TileLayoutModel::serialize(const TileProfileState& state, QList<TileItem> tiles) {
    std::sort(tiles.begin(), tiles.end(), [](const TileItem& a, const TileItem& b) {
        return std::tie(a.row, a.col) < std::tie(b.row, b.col);
    });
    QJsonArray list;
    for (const TileItem& t : tiles)
        list.append(QJsonObject{{"col", t.col},
                                {"row", t.row},
                                {"colSpan", t.colSpan},
                                {"rowSpan", t.rowSpan},
                                {"cameraId", t.cameraId},
                                {"siteId", t.siteId}});
    const QJsonObject root{{"columns", state.columns},
                           {"template", state.templateId},
                           {"tiles", list}};
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

QString TileLayoutModel::storedLayout(const QString& profileId) const {
    QHash<QString, TileCameraBindingRecord> bindings;
    for (const TileCameraBindingRecord& b : m_db->loadTileCameraBindings(profileId))
        bindings.insert(b.tileId, b);
    QList<TileItem> tiles;
    for (const TileFormationRecord& f : m_db->loadTileFormations(profileId)) {
        const TileCameraBindingRecord b = bindings.value(f.id);
        tiles.append({f.id, f.col, f.row, f.colSpan, f.rowSpan, b.cameraId, b.siteId});
    }
    return serialize(m_db->loadTileProfileState(profileId), tiles);
}

bool TileLayoutModel::profileDirty(const QString& profileId) const {
    auto stored = [this](const QString& id) {
        const TileProfileState state = m_db->loadTileProfileState(id);
        return !state.savedLayout.isEmpty() && storedLayout(id) != state.savedLayout;
    };
    if (profileId == m_activeProfileId ? m_dirty : stored(profileId))
        return true;
    const QStringList extras = extraMatrixIds(profileId);
    return std::any_of(extras.cbegin(), extras.cend(), stored);
}

void TileLayoutModel::updateDirty() {
    const bool dirty = !m_activeProfileId.isEmpty() && serialize() != m_state.savedLayout;
    if (dirty == m_dirty)
        return;
    m_dirty = dirty;
    emit dirtyChanged();
}

void TileLayoutModel::onEdited() {
    // Moving or resizing a template's tiles makes the layout custom, on the
    // template's columns.
    if (m_state.templateId != QLatin1String("custom")) {
        QList<Slot> now;
        for (const TileItem& t : std::as_const(m_tiles))
            now.append({t.col, t.row, t.colSpan, t.rowSpan});
        QList<Slot> cells = templateFor(m_state.templateId).cells;
        auto key = [](const Slot& a) { return std::tie(a.row, a.col, a.colSpan, a.rowSpan); };
        auto less = [&](const Slot& a, const Slot& b) { return key(a) < key(b); };
        std::sort(now.begin(), now.end(), less);
        std::sort(cells.begin(), cells.end(), less);
        const bool same = std::equal(now.cbegin(), now.cend(), cells.cbegin(), cells.cend(),
                                     [&](const Slot& a, const Slot& b) { return key(a) == key(b); });
        if (!same) {
            m_state.templateId = QStringLiteral("custom");
            m_db->saveTileProfileState(m_activeProfileId, m_state);
        }
    }
    emit layoutChanged();
    updateDirty();
}

void TileLayoutModel::replaceTiles(const QList<TileItem>& tiles) {
    beginResetModel();
    for (const TileItem& t : std::as_const(m_tiles))
        m_db->deleteTileFormation(t.id);
    m_tiles.clear();
    for (TileItem t : tiles) {
        t.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_db->insertTileFormation(t.id, m_activeProfileId, t.col, t.row, t.colSpan, t.rowSpan);
        if (!t.siteId.isEmpty())
            m_db->upsertTileCameraBinding(m_activeProfileId, t.id, t.siteId, t.cameraId);
        m_tiles.append(t);
    }
    endResetModel();
    emit layoutChanged();
    updateDirty();
}

void TileLayoutModel::save() {
    if (m_activeProfileId.isEmpty())
        return;
    m_state.savedLayout = serialize();
    m_db->saveTileProfileState(m_activeProfileId, m_state);
    updateDirty();
    emit profilesChanged();
}

void TileLayoutModel::revert() {
    if (m_activeProfileId.isEmpty() || !m_dirty)
        return;
    const QJsonObject root = QJsonDocument::fromJson(m_state.savedLayout.toUtf8()).object();
    m_state.columns = root["columns"].toInt(kCustomColumns);
    m_state.templateId = root["template"].toString(QStringLiteral("custom"));
    m_db->saveTileProfileState(m_activeProfileId, m_state);
    replaceTiles(tilesOf(root));
    emit profilesChanged();
}

QList<TileItem> TileLayoutModel::tilesOf(const QJsonObject& layout) {
    QList<TileItem> tiles;
    for (const QJsonValue& v : layout["tiles"].toArray())
        tiles.append({{}, v["col"].toInt(), v["row"].toInt(), v["colSpan"].toInt(1),
                      v["rowSpan"].toInt(1), v["cameraId"].toString(), v["siteId"].toString()});
    return tiles;
}

void TileLayoutModel::revertStored(const QString& matrixId) {
    TileProfileState state = m_db->loadTileProfileState(matrixId);
    if (state.savedLayout.isEmpty() || storedLayout(matrixId) == state.savedLayout)
        return;
    const QJsonObject root = QJsonDocument::fromJson(state.savedLayout.toUtf8()).object();
    state.columns = root["columns"].toInt(kCustomColumns);
    state.templateId = root["template"].toString(QStringLiteral("custom"));
    m_db->saveTileProfileState(matrixId, state);
    for (const TileFormationRecord& f : m_db->loadTileFormations(matrixId))
        m_db->deleteTileFormation(f.id);
    for (const TileItem& t : tilesOf(root)) {
        const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_db->insertTileFormation(id, matrixId, t.col, t.row, t.colSpan, t.rowSpan);
        if (!t.siteId.isEmpty())
            m_db->upsertTileCameraBinding(matrixId, id, t.siteId, t.cameraId);
    }
}

void TileLayoutModel::copyMatrices(const QString& fromProfileId, const QString& toProfileId) {
    const QString site = profileSiteId(toProfileId);
    for (ProfileMatrixRecord m : m_db->loadProfileMatrices(fromProfileId)) {
        if (m.matrixId != fromProfileId) {
            const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            m_db->insertTileProfile(id, QStringLiteral(""), site);
            copyProfile(storedLayout(m.matrixId), id);
            m.matrixId = id;
        } else {
            m.matrixId = toProfileId;
        }
        m.profileId = toProfileId;
        m_db->saveProfileMatrix(m);
    }
}

void TileLayoutModel::copyProfile(const QString& fromLayout, const QString& toProfileId) {
    const QJsonObject root = QJsonDocument::fromJson(fromLayout.toUtf8()).object();
    TileProfileState state;
    state.columns = root["columns"].toInt(kCustomColumns);
    state.templateId = root["template"].toString(QStringLiteral("custom"));
    state.savedLayout = fromLayout;
    m_db->saveTileProfileState(toProfileId, state);
    for (const QJsonValue& v : root["tiles"].toArray()) {
        const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_db->insertTileFormation(id, toProfileId, v["col"].toInt(), v["row"].toInt(),
                                  v["colSpan"].toInt(1), v["rowSpan"].toInt(1));
        if (!v["siteId"].toString().isEmpty())
            m_db->upsertTileCameraBinding(toProfileId, id, v["siteId"].toString(),
                                          v["cameraId"].toString());
    }
}

QString TileLayoutModel::saveAs(const QString& name) {
    if (m_activeProfileId.isEmpty() || name.trimmed().isEmpty())
        return {};
    const QString layout = serialize();
    const QString id = createProfile(name.trimmed());
    if (id.isEmpty())
        return {};
    copyProfile(layout, id);
    copyMatrices(m_activeProfileId, id);
    revert();
    for (const QString& extra : extraMatrixIds(m_activeProfileId))
        revertStored(extra);
    setActiveProfileId(id);
    emit profilesChanged();
    return id;
}

QString TileLayoutModel::duplicateProfile(const QString& profileId, const QString& name) {
    if (name.trimmed().isEmpty())
        return {};
    const QString layout = profileId == m_activeProfileId ? serialize() : storedLayout(profileId);
    const QString id = createProfile(name.trimmed());
    if (!id.isEmpty()) {
        copyProfile(layout, id);
        copyMatrices(profileId, id);
    }
    emit profilesChanged();
    return id;
}

// - Helpers -

bool TileLayoutModel::wouldOverlap(const QString& excludeId, int col, int row,
                                    int colSpan, int rowSpan) const {
    for (const TileItem& t : m_tiles) {
        if (t.id == excludeId)
            continue;
        if (col < t.col + t.colSpan && col + colSpan > t.col
            && row < t.row + t.rowSpan && row + rowSpan > t.row)
            return true;
    }
    return false;
}

int TileLayoutModel::tileIndex(const QString& tileId) const {
    for (int i = 0; i < m_tiles.size(); ++i)
        if (m_tiles[i].id == tileId)
            return i;
    return -1;
}
