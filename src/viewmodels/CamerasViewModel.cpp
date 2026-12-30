// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "CamerasViewModel.h"
#include "BackendClient.h"
#include "CameraModel.h"
#include "CommandRegistry.h"
#include "ShellViewModel.h"
#include "SiteManager.h"
#include <QRegularExpression>

namespace {

const QString kWrite = QStringLiteral("cameras.write");

QVariant role(const QModelIndex& index, int role) { return index.data(role); }

} // namespace

// ---------------------------------------------------------------- rows

CameraRows::CameraRows(QObject* parent) : QSortFilterProxyModel(parent) {
    setDynamicSortFilter(true);
}

// Qt 6.10 brackets a filter change; the release builds with Qt 6.8, which
// has only invalidateRowsFilter().
void CameraRows::setStatus(const QString& status) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    m_status = status;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    m_status = status;
    invalidateRowsFilter();
#endif
}

void CameraRows::setQuery(const QString& query) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    m_query = query.trimmed();
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    m_query = query.trimmed();
    invalidateRowsFilter();
#endif
}

QString CameraRows::statusOf(const QModelIndex& i) {
    if (!role(i, CameraModel::CameraEnabledRole).toBool())
        return QStringLiteral("disabled");
    if (role(i, CameraModel::CameraRecordingRole).toBool())
        return QStringLiteral("recording");
    if (role(i, CameraModel::CameraDesiredRecordingRole).toBool())
        return QStringLiteral("problem");
    return QStringLiteral("idle");
}

QString CameraRows::idAt(int row) const {
    return index(row, 0).data(CameraModel::CameraIdRole).toString();
}

bool CameraRows::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const {
    const QModelIndex i = sourceModel()->index(sourceRow, 0, sourceParent);
    if (m_status != QLatin1String("all") && statusOf(i) != m_status)
        return false;
    if (m_query.isEmpty())
        return true;
    for (int r : {int(CameraModel::CameraNameRole), int(CameraModel::CameraLocationRole),
                  int(CameraModel::CameraModelRole), int(CameraModel::CameraManufacturerRole)})
        if (role(i, r).toString().contains(m_query, Qt::CaseInsensitive))
            return true;
    return false;
}

QVariant CameraRows::data(const QModelIndex& index, int r) const {
    if (r < StatusTextRole)
        return QSortFilterProxyModel::data(index, r);
    const QModelIndex i = mapToSource(index);
    switch (r) {
    case StatusTextRole: {
        const QString s = statusOf(i);
        return s == QLatin1String("recording") ? tr("Recording")
             : s == QLatin1String("problem")   ? tr("Can't record")
             : s == QLatin1String("disabled")  ? tr("Disabled")
                                               : tr("Not recording");
    }
    case StatusToneRole: {
        const QString s = statusOf(i);
        return s == QLatin1String("recording") ? QStringLiteral("recording")
             : s == QLatin1String("problem")   ? QStringLiteral("warning")
                                               : QStringLiteral("muted");
    }
    case ModelTextRole:
        return QStringList{role(i, CameraModel::CameraManufacturerRole).toString(),
                           role(i, CameraModel::CameraModelRole).toString()}
            .filter(QRegularExpression(QStringLiteral("\\S")))
            .join(QLatin1Char(' '));
    case StreamsTextRole:
        return role(i, CameraModel::CameraSubRtspUrlRole).toString().isEmpty() ? tr("Main only")
                                                                               : tr("Main and sub");
    case MotionTextRole:
        if (!role(i, CameraModel::CameraMotionEnabledRole).toBool())
            return tr("Off");
        return role(i, CameraModel::CameraMotionModeRole).toString() == QLatin1String("full")
                   ? tr("Every frame")
                   : tr("Key frames");
    case LiveStreamTextRole:
        return role(i, CameraModel::CameraLiveViewStreamRole).toString() == QLatin1String("main")
                   ? tr("Main")
                   : tr("Sub");
    default:
        return {};
    }
}

QHash<int, QByteArray> CameraRows::roleNames() const {
    QHash<int, QByteArray> names = QSortFilterProxyModel::roleNames();
    names.insert(StatusTextRole, "statusText");
    names.insert(StatusToneRole, "statusTone");
    names.insert(ModelTextRole, "modelText");
    names.insert(StreamsTextRole, "streamsText");
    names.insert(MotionTextRole, "motionText");
    names.insert(LiveStreamTextRole, "liveStreamText");
    return names;
}

// ---------------------------------------------------------------- view model

CamerasViewModel::CamerasViewModel(CameraModel* cameras, SiteManager* sites,
                                   CommandRegistry* commands, QObject* parent)
    : QObject(parent), m_cameras(cameras), m_sites(sites), m_commands(commands) {
    m_rows.setSourceModel(cameras);
    if (cameras) {
        for (auto signal : {&QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved})
            connect(cameras, signal, this, [this] {
                dropMissingSelection();
                emit sectionsChanged();
            });
        connect(cameras, &QAbstractItemModel::modelReset, this, [this] {
            dropMissingSelection();
            emit sectionsChanged();
        });
        connect(cameras, &QAbstractItemModel::dataChanged, this, &CamerasViewModel::sectionsChanged);
        connect(cameras, &CameraModel::deleteFailed, this,
                [this](const QString&, const QString& message) { emit toast(message); });
        connect(cameras, &CameraModel::enableRollback, this, [this] {
            emit toast(tr("The camera could not be changed."));
        });
    }
    if (sites)
        connect(sites, &SiteManager::activeSiteChanged, this, &CamerasViewModel::watchClient);
    if (commands)
        connect(commands, &CommandRegistry::triggered, this, &CamerasViewModel::onCommand);
    if (auto* shell = QmlInstance<ShellViewModel>::find())
        connect(shell, &ShellViewModel::currentAreaChanged, this, &CamerasViewModel::updateCommands);
    watchClient();
}

BackendClient* CamerasViewModel::client() const {
    return m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
}

void CamerasViewModel::watchClient() {
    BackendClient* c = client();
    if (c == m_client)
        return;
    if (m_client)
        disconnect(m_client, nullptr, this, nullptr);
    m_client = c;
    if (m_client)
        connect(m_client, &BackendClient::permissionsChanged, this, [this] {
            emit permissionsChanged();
            updateCommands();
        });
    emit permissionsChanged();
    updateCommands();
}

void CamerasViewModel::setStatus(const QString& status) {
    if (m_status == status)
        return;
    m_status = status;
    m_rows.setStatus(status);
    emit statusChanged();
    emit sectionsChanged();
}

void CamerasViewModel::setQuery(const QString& query) {
    if (m_query == query)
        return;
    m_query = query;
    m_rows.setQuery(query);
    emit queryChanged();
    emit sectionsChanged();
}

QVariantList CamerasViewModel::sections() const {
    QHash<QString, int> counts;
    const int total = m_cameras ? m_cameras->rowCount() : 0;
    for (int r = 0; r < total; ++r)
        ++counts[CameraRows::statusOf(m_cameras->index(r))];
    auto section = [&](const QString& id, const QString& title, int count, const QString& tone) {
        return QVariantMap{{"sectionId", id}, {"title", title}, {"count", count}, {"tone", tone}};
    };
    return {
        section("all", tr("All cameras"), total, QString()),
        section("recording", tr("Recording"), counts.value("recording"), "recording"),
        section("problem", tr("Can't record"), counts.value("problem"), "warning"),
        section("idle", tr("Not recording"), counts.value("idle"), "muted"),
        section("disabled", tr("Disabled"), counts.value("disabled"), "muted"),
    };
}

bool CamerasViewModel::canWrite() const {
    return m_client && m_client->permissions().contains(kWrite);
}

QString CamerasViewModel::writeReason() const {
    if (!m_client || !m_client->hasSession())
        return tr("Connect to a site first");
    return canWrite() ? QString() : tr("Your role can't change cameras");
}

QString CamerasViewModel::emptyText() const {
    if (m_rows.rowCount() > 0)
        return {};
    if (!m_cameras || m_cameras->rowCount() == 0)
        return m_client && m_client->hasSession() ? tr("No cameras yet. Add one to start recording.")
                                                  : tr("Connect to a site to see its cameras.");
    return tr("No camera matches the filter.");
}

QString CamerasViewModel::enableText() const {
    return m_selected.size() > 1 ? tr("Enable %1 cameras").arg(m_selected.size()) : tr("Enable");
}

QString CamerasViewModel::disableText() const {
    return m_selected.size() > 1 ? tr("Disable %1 cameras").arg(m_selected.size()) : tr("Disable");
}

QString CamerasViewModel::deleteText() const {
    return m_selected.size() > 1 ? tr("Delete %1 cameras").arg(m_selected.size()) : tr("Delete");
}

void CamerasViewModel::selectRows(const QList<int>& rows) {
    QStringList ids;
    for (int row : rows) {
        const QString id = m_rows.idAt(row);
        if (!id.isEmpty() && !ids.contains(id))
            ids << id;
    }
    if (ids == m_selected)
        return;
    m_selected = ids;
    emit selectionChanged();
    updateCommands();
}

void CamerasViewModel::dropMissingSelection() {
    if (!m_cameras)
        return;
    QStringList kept;
    for (const QString& id : std::as_const(m_selected))
        if (m_cameras->cameraIndexById(id) >= 0)
            kept << id;
    if (kept != m_selected) {
        m_selected = kept;
        emit selectionChanged();
        updateCommands();
    }
}

void CamerasViewModel::enableSelected(bool enabled) {
    if (!canWrite() || !m_cameras)
        return;
    for (const QString& id : std::as_const(m_selected))
        m_cameras->setEnabled(id, enabled);
}

void CamerasViewModel::requestDelete() {
    if (!canWrite() || m_selected.isEmpty())
        return;
    m_toDelete = m_selected;
    setDeleteDialogOpen(true);
}

QString CamerasViewModel::deleteQuestion() const {
    if (m_toDelete.size() == 1 && m_cameras) {
        const QString name = m_cameras->cameraById(m_toDelete.first()).value("cameraName").toString();
        return tr("Delete %1? Its recordings stay until retention removes them.").arg(name);
    }
    return tr("Delete %1 cameras? Their recordings stay until retention removes them.")
        .arg(m_toDelete.size());
}

void CamerasViewModel::confirmDelete() {
    if (m_cameras && canWrite())
        for (const QString& id : std::as_const(m_toDelete))
            m_cameras->deleteCamera(id);
    m_toDelete.clear();
    setDeleteDialogOpen(false);
}

void CamerasViewModel::setDeleteDialogOpen(bool open) {
    if (m_deleteOpen == open)
        return;
    m_deleteOpen = open;
    emit deleteDialogChanged();
}

void CamerasViewModel::setAddDialogOpen(bool open) {
    if (m_addOpen == open)
        return;
    m_addOpen = open;
    emit addDialogChanged();
}

void CamerasViewModel::updateCommands() {
    auto* shell = QmlInstance<ShellViewModel>::find();
    if (!m_commands || !shell || shell->currentArea() != QLatin1String("cameras"))
        return;
    const QString reason = writeReason();
    m_commands->setEnabled(QStringLiteral("item.add"), canWrite(), reason);
    m_commands->setEnabled(QStringLiteral("item.delete"), canWrite() && !m_selected.isEmpty(),
                           canWrite() ? tr("Select a camera first") : reason);
}

void CamerasViewModel::onCommand(const QString& id) {
    auto* shell = QmlInstance<ShellViewModel>::find();
    if (!shell || shell->currentArea() != QLatin1String("cameras"))
        return;
    if (id == QLatin1String("item.add") && canWrite())
        setAddDialogOpen(true);
    else if (id == QLatin1String("list.filter"))
        emit filterFocusRequested();
    else if (id == QLatin1String("item.delete"))
        requestDelete();
    else if (id == QLatin1String("item.open") && !currentId().isEmpty())
        emit inspectorFocusRequested();
}
