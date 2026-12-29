// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "SiteCameraDirectory.h"

#include "BackendClient.h"
#include "CameraKey.h"
#include "CameraModel.h"
#include "LiveTiming.h"
#include "LiveViewLogging.h"
#include "RestreamAuth.h"
#include "SiteManager.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QRestReply>

namespace {
constexpr int kRefreshIntervalMs = 30000;
}

SiteCameraDirectory::SiteCameraDirectory(SiteManager* sites, QObject* parent)
    : QAbstractListModel(parent), m_sites(sites) {
    connect(m_sites, &SiteManager::countChanged, this, &SiteCameraDirectory::sync);
    connect(m_sites, &SiteManager::activeSiteChanged, this, &SiteCameraDirectory::sync);
    connect(m_sites, &QAbstractItemModel::dataChanged, this, &SiteCameraDirectory::sync);
    m_refreshTimer.setInterval(kRefreshIntervalMs);
    connect(&m_refreshTimer, &QTimer::timeout, this, &SiteCameraDirectory::refresh);
    m_refreshTimer.start();
    m_revealTimer.setSingleShot(true);
    m_revealTimer.setInterval(kRevealMs);
    connect(&m_revealTimer, &QTimer::timeout, this, [this] { setRevealedRow(-1); });
    sync();
}

int SiteCameraDirectory::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant SiteCameraDirectory::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Row& row = m_rows.at(index.row());
    const Block& block = m_blocks.at(row.block);
    const CameraDto* cam = row.camera >= 0 ? &block.cameras.at(row.camera) : nullptr;
    switch (role) {
    case SiteIdRole:
        return block.siteId;
    case SiteNameRole:
        return block.name;
    case SiteStateRole:
        return block.state;
    case SiteStateTextRole:
        return cam ? QString() : stateText(block);
    case CameraIdRole:
        return cam ? cam->id : QString();
    case CameraNameRole:
        return cam ? cam->name : QString();
    case CameraLocationRole:
        return cam ? cam->location : QString();
    case CameraRecordingRole:
        return cam && cam->recording;
    case RevealedRole:
        return index.row() == m_revealedRow;
    default:
        return {};
    }
}

QHash<int, QByteArray> SiteCameraDirectory::roleNames() const {
    return {{SiteIdRole, "siteId"},
            {SiteNameRole, "siteName"},
            {SiteStateRole, "siteState"},
            {SiteStateTextRole, "siteStateText"},
            {CameraIdRole, "cameraId"},
            {CameraNameRole, "cameraName"},
            {CameraLocationRole, "cameraLocation"},
            {CameraRecordingRole, "cameraRecording"},
            {RevealedRole, "revealed"}};
}

bool SiteCameraDirectory::reveal(const QString& key) {
    const CameraKey::Parts parts = CameraKey::split(key);
    int found = -1;
    for (int i = 0; i < m_rows.size() && !parts.siteId.isEmpty(); ++i) {
        const Block& block = m_blocks.at(m_rows.at(i).block);
        const int camera = m_rows.at(i).camera;
        if (camera >= 0 && block.siteId == parts.siteId &&
            block.cameras.at(camera).id == parts.cameraId) {
            found = i;
            break;
        }
    }
    setRevealedRow(found);
    if (found < 0)
        return false;
    m_revealTimer.start();
    return true;
}

void SiteCameraDirectory::setRevealedRow(int row) {
    if (row == m_revealedRow)
        return;
    const int old = m_revealedRow;
    m_revealedRow = row;
    for (int r : {old, row})
        if (r >= 0 && r < m_rows.size())
            emit dataChanged(index(r), index(r), {RevealedRole});
    emit revealedRowChanged();
}

QString SiteCameraDirectory::stateText(const Block& block) {
    if (block.state == QLatin1String("signedOut"))
        return tr("Not signed in");
    if (block.state == QLatin1String("offline"))
        return tr("Offline");
    if (block.state == QLatin1String("loading"))
        return tr("Loading…");
    return tr("No cameras");
}

QVariantMap SiteCameraDirectory::camera(const QString& siteId, const QString& cameraId) const {
    const CameraDto* cam = find(siteId, cameraId);
    if (!cam)
        return {};
    return {{QStringLiteral("siteName"), m_blocks.at(blockIndex(siteId)).name},
            {QStringLiteral("cameraId"), cam->id},
            {QStringLiteral("cameraName"), cam->name},
            {QStringLiteral("cameraLocation"), cam->location},
            {QStringLiteral("cameraRecording"), cam->recording},
            {QStringLiteral("cameraSubRtspUrl"), cam->subRtspUrl},
            {QStringLiteral("cameraSubRestreamUrl"), cam->subRestreamUrl},
            {QStringLiteral("cameraMainRestreamUrl"), cam->mainRestreamUrl}};
}

QString SiteCameraDirectory::siteState(const QString& siteId) const {
    const int b = blockIndex(siteId);
    return b < 0 ? QString() : m_blocks.at(b).state;
}

bool SiteCameraDirectory::recordingCounts(const QString& siteId, int* enabled,
                                          int* recording) const {
    const int b = blockIndex(siteId);
    if (b < 0 || m_blocks.at(b).state != QLatin1String("ready"))
        return false;
    for (const CameraDto& cam : m_blocks.at(b).cameras) {
        if (!cam.enabled)
            continue;
        ++*enabled;
        if (cam.recording)
            ++*recording;
    }
    return true;
}

void SiteCameraDirectory::sync() {
    QList<Block> next;
    QStringList toFetch;
    const QString active = m_sites->activeSiteId();
    for (int i = 0; i < m_sites->rowCount(); ++i) {
        const QModelIndex idx = m_sites->index(i);
        const QString siteId = idx.data(SiteManager::SiteIdRole).toString();
        if (siteId == active || idx.data(SiteManager::SiteProRequiredRole).toBool())
            continue;
        BackendClient* client = m_sites->clientForSite(siteId);
        const int old = blockIndex(siteId);
        if (old >= 0 && m_blocks.at(old).client == client) {
            Block kept = m_blocks.at(old);
            kept.name = idx.data(SiteManager::SiteNameRole).toString();
            next.append(kept);
            m_blocks[old].connections.clear(); // moved into kept
            continue;
        }
        Block block;
        block.siteId = siteId;
        block.name = idx.data(SiteManager::SiteNameRole).toString();
        block.client = client;
        block.state = QStringLiteral("loading");
        if (client) {
            block.connections = {
                connect(client, &BackendClient::sessionChanged, this,
                        [this, siteId] { fetch(siteId); }),
                connect(client, &BackendClient::statusChanged, this,
                        [this, siteId, client] {
                            const int b = blockIndex(siteId);
                            if (b < 0)
                                return;
                            if (client->status() == BackendClient::Status::Error) {
                                m_blocks[b].wasDown = true;
                                setState(siteId, QStringLiteral("offline"));
                            } else if (client->status() == BackendClient::Status::Online) {
                                const bool recovered = m_blocks[b].wasDown;
                                m_blocks[b].wasDown = false;
                                fetch(siteId);
                                if (recovered)
                                    emit backendRecovered(siteId);
                            }
                        }),
            };
        }
        next.append(block);
        toFetch.append(siteId);
    }
    for (const Block& block : std::as_const(m_blocks))
        if (block.forTest)
            next.append(block);
    for (const Block& gone : std::as_const(m_blocks))
        for (const auto& c : gone.connections)
            disconnect(c);
    // A status change of any site lands here too: rebuild only when the
    // listed sites changed.
    bool sameSites = next.size() == m_blocks.size();
    for (int i = 0; sameSites && i < next.size(); ++i)
        sameSites = next.at(i).siteId == m_blocks.at(i).siteId &&
                    next.at(i).name == m_blocks.at(i).name;
    m_blocks = std::move(next);
    if (!sameSites)
        rebuildRows();
    for (const QString& siteId : std::as_const(toFetch))
        fetch(siteId);
}

void SiteCameraDirectory::refresh() {
    for (const Block& block : std::as_const(m_blocks))
        fetch(block.siteId);
}

void SiteCameraDirectory::fetch(const QString& siteId) {
    const int b = blockIndex(siteId);
    if (b < 0)
        return;
    BackendClient* client = m_blocks.at(b).client;
    if (!client) {
        setState(siteId, QStringLiteral("offline"));
        return;
    }
    if (!client->hasSession()) {
        if (!m_blocks.at(b).cameras.isEmpty()) {
            m_blocks[b].cameras.clear();
            rebuildRows();
        }
        setState(siteId, QStringLiteral("signedOut"));
        return;
    }
    const QString nodeId = client->nodeId();
    QPointer<BackendClient> guard(client);
    client->get(QStringLiteral("/cameras"), this, [this, siteId, nodeId, guard](QRestReply& reply) {
        const int at = blockIndex(siteId);
        if (at < 0 || !guard || m_blocks.at(at).client != guard)
            return;
        const auto doc = reply.isSuccess() ? reply.readJson() : std::nullopt;
        if (!doc || !doc->isArray()) {
            setState(siteId, reply.httpStatus() == 401 ? QStringLiteral("signedOut")
                                                        : QStringLiteral("offline"));
            return;
        }
        QList<CameraDto> cameras;
        for (const auto& v : doc->array()) {
            cameras.append(CameraModel::fromJson(v.toObject(), nodeId));
            RestreamAuth::bind(cameras.last().subRestreamUrl, guard);
            RestreamAuth::bind(cameras.last().mainRestreamUrl, guard);
        }
        Block& block = m_blocks[at];
        const bool same = cameras == block.cameras && block.state == QLatin1String("ready");
        block.cameras = std::move(cameras);
        block.state = QStringLiteral("ready");
        if (same)
            return;
        rebuildRows();
        emit camerasChanged(siteId);
    });
}

void SiteCameraDirectory::startRestream(const QString& siteId, const QString& cameraId, bool sub) {
    const CameraDto* cam = find(siteId, cameraId);
    const int b = blockIndex(siteId);
    if (!cam || b < 0 || !m_blocks.at(b).client)
        return;
    BackendClient* client = m_blocks.at(b).client;
    // A camera with one RTSP stream serves main for the sub request.
    const bool actualSub = sub && !cam->subRtspUrl.isEmpty();
    const QString path = "/cameras/" + cameraId + "/restream/start?quality=" +
                         (actualSub ? "sub" : "main");
    QPointer<BackendClient> guard(client);
    const QString key = siteId + QLatin1Char('/') + cameraId;
    LiveTiming::mark(key, QStringLiteral("start request"));
    client->post(path, {}, this, [this, siteId, cameraId, sub, guard, key](QRestReply& reply) {
        LiveTiming::mark(key, QStringLiteral("start reply %1").arg(reply.httpStatus()));
        const auto doc = reply.isSuccess() ? reply.readJson() : std::nullopt;
        CameraDto* cam = find(siteId, cameraId);
        if (!doc || !doc->isObject() || !cam || !guard) {
            qCWarning(lcLiveView) << "restream/start failed for" << siteId << cameraId
                                  << reply.httpStatus();
            emit restreamStartFailed(siteId, cameraId, sub);
            return;
        }
        const QString url = doc->object().value("restream_url").toString();
        RestreamAuth::bind(url, guard, doc->object().value("tls_fingerprint_sha256").toString());
        LiveTiming::bindUrl(url, key);
        (sub ? cam->subRestreamUrl : cam->mainRestreamUrl) = url;
        emit restreamStateChanged(siteId, cameraId, url, sub);
    });
}

void SiteCameraDirectory::setRecording(const QString& siteId, const QString& cameraId, bool on) {
    const int b = blockIndex(siteId);
    if (!find(siteId, cameraId) || b < 0 || !m_blocks.at(b).client)
        return;
    const QString path =
        "/cameras/" + cameraId + (on ? QStringLiteral("/recording/start") : QStringLiteral("/recording/stop"));
    m_blocks.at(b).client->post(path, {}, this, [this, siteId, cameraId, on](QRestReply& reply) {
        CameraDto* cam = find(siteId, cameraId);
        if (!reply.isSuccess() || !cam)
            return;
        cam->recording = on;
        for (int r = 0; r < m_rows.size(); ++r) {
            const Row& row = m_rows.at(r);
            if (m_blocks.at(row.block).siteId == siteId && row.camera >= 0 &&
                m_blocks.at(row.block).cameras.at(row.camera).id == cameraId)
                emit dataChanged(index(r), index(r), {CameraRecordingRole});
        }
        emit recordingStateChanged(siteId, cameraId, on);
    });
}

void SiteCameraDirectory::stopRestream(const QString& siteId, const QString& cameraId, bool sub) {
    const CameraDto* cam = find(siteId, cameraId);
    const int b = blockIndex(siteId);
    if (!cam || b < 0 || !m_blocks.at(b).client)
        return;
    const bool actualSub = sub && !cam->subRtspUrl.isEmpty();
    const QString path = "/cameras/" + cameraId + "/restream/stop?quality=" +
                         (actualSub ? "sub" : "main");
    m_blocks.at(b).client->post(path, {}, this, [this, siteId, cameraId, sub](QRestReply& reply) {
        CameraDto* cam = find(siteId, cameraId);
        if (!reply.isSuccess() || !cam)
            return;
        (sub ? cam->subRestreamUrl : cam->mainRestreamUrl).clear();
        emit restreamStateChanged(siteId, cameraId, QString(), sub);
    });
}

void SiteCameraDirectory::rebuildRows() {
    beginResetModel();
    m_revealedRow = -1;
    m_revealTimer.stop();
    m_rows.clear();
    for (int b = 0; b < m_blocks.size(); ++b) {
        if (m_blocks.at(b).cameras.isEmpty()) {
            m_rows.append({b, -1});
            continue;
        }
        for (int c = 0; c < m_blocks.at(b).cameras.size(); ++c)
            m_rows.append({b, c});
    }
    endResetModel();
    emit countChanged();
    emit revealedRowChanged();
}

void SiteCameraDirectory::setState(const QString& siteId, const QString& state) {
    const int b = blockIndex(siteId);
    if (b < 0 || m_blocks.at(b).state == state)
        return;
    m_blocks[b].state = state;
    for (int r = 0; r < m_rows.size(); ++r)
        if (m_rows.at(r).block == b)
            emit dataChanged(index(r), index(r), {SiteStateRole, SiteStateTextRole});
}

int SiteCameraDirectory::blockIndex(const QString& siteId) const {
    for (int i = 0; i < m_blocks.size(); ++i)
        if (m_blocks.at(i).siteId == siteId)
            return i;
    return -1;
}

CameraDto* SiteCameraDirectory::find(const QString& siteId, const QString& cameraId) {
    const int b = blockIndex(siteId);
    if (b < 0)
        return nullptr;
    for (CameraDto& cam : m_blocks[b].cameras)
        if (cam.id == cameraId)
            return &cam;
    return nullptr;
}

const CameraDto* SiteCameraDirectory::find(const QString& siteId, const QString& cameraId) const {
    return const_cast<SiteCameraDirectory*>(this)->find(siteId, cameraId);
}

void SiteCameraDirectory::insertTestCamera(const QString& siteId, const QString& siteName,
                                           const QString& cameraId, const QString& cameraName) {
    int b = blockIndex(siteId);
    if (b < 0) {
        Block block;
        block.siteId = siteId;
        block.name = siteName;
        block.forTest = true;
        m_blocks.append(block);
        b = m_blocks.size() - 1;
    }
    CameraDto cam;
    cam.id = cameraId;
    cam.name = cameraName;
    cam.subRtspUrl = QStringLiteral("rtsp://camera/sub");
    m_blocks[b].cameras.append(cam);
    m_blocks[b].state = QStringLiteral("ready");
    rebuildRows();
    emit camerasChanged(siteId);
}

void SiteCameraDirectory::setRestreamUrlForTest(const QString& siteId, const QString& cameraId,
                                                const QString& url) {
    if (CameraDto* cam = find(siteId, cameraId)) {
        cam->subRestreamUrl = url;
        emit restreamStateChanged(siteId, cameraId, url, true);
    }
}

void SiteCameraDirectory::clearTestCameras() {
    m_blocks.clear();
    rebuildRows();
    sync();
}
