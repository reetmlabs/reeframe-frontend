// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "CameraModel.h"
#include "CameraKey.h"
#include "SiteFacts.h"
#include "SiteCameraDirectory.h"
#include "JsonTime.h"
#include "ApiError.h"
#include "BackendClient.h"
#include "LiveTiming.h"
#include "LiveViewLogging.h"
#include "RestreamAuth.h"
#include "SiteManager.h"
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRestReply>

namespace {
constexpr int kRefreshIntervalMs = 30000;
}

CameraModel::CameraModel(SiteManager* siteManager, QObject* parent)
    : QAbstractListModel(parent), m_siteManager(siteManager) {
    connect(siteManager, &SiteManager::activeSiteChanged, this, &CameraModel::onActiveSiteChanged);
    connect(this, &QAbstractItemModel::rowsInserted, this, &CameraModel::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &CameraModel::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &CameraModel::countChanged);
    m_refreshTimer.setInterval(kRefreshIntervalMs);
    connect(&m_refreshTimer, &QTimer::timeout, this, &CameraModel::onRefreshTimer);
    m_refreshTimer.start();
}

void CameraModel::setRefreshIntervalMs(int ms) {
    if (ms == m_refreshTimer.interval())
        return;
    m_refreshTimer.setInterval(ms);
    emit refreshIntervalMsChanged();
}

void CameraModel::onRefreshTimer() {
    auto* client = m_siteManager->clientForSite(m_siteManager->activeSiteId());
    if (client && client->status() == BackendClient::Status::Online && client->hasSession())
        refresh();
}

void CameraModel::onActiveSiteChanged() {
    auto* client = m_siteManager->clientForSite(m_siteManager->activeSiteId());
    // A client that was destroyed leaves a null pointer, which must not
    // match "no client" and skip the reset below.
    if (client && client == m_statusConnectedClient) {
        refresh();
        return;
    }
    m_statusConnectedClient = client;

    QObject::disconnect(m_sessionConnection);
    QObject::disconnect(m_statusConnection);
    QObject::disconnect(m_tokenRejectedConnection);
    // A refresh() in flight against the previous site's client may never
    // reply if that client gets destroyed first, leaving loading stuck true.
    setLoading(false);
    m_hasFetchedForClient = false;
    setAuthRejected(client && client->tokenRejected());
    if (client) {
        m_tokenRejectedConnection =
            connect(client, &BackendClient::tokenRejectedChanged, this,
                    [this, client] { setAuthRejected(client->tokenRejected()); });
        m_sessionConnection =
            connect(client, &BackendClient::sessionChanged, this, &CameraModel::refresh);
        m_statusConnection = connect(client, &BackendClient::statusChanged, this, [this, client] {
            qCDebug(lcLiveView) << "backend status" << client->status() << "wasDown" << m_wasDown;
            if (client->status() == BackendClient::Status::Error) {
                m_wasDown = true;
            } else if (client->status() == BackendClient::Status::Online) {
                const bool wasDown = m_wasDown;
                m_wasDown = false;
                refresh();
                if (wasDown) {
                    qCDebug(lcLiveView) << "backend recovered, requesting fresh restreams";
                    emit backendRecovered();
                }
            }
        });
    }
    refresh();
}

int CameraModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_cameras.size();
}

QVariant CameraModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_cameras.size())
        return {};
    const auto& cam = m_cameras.at(index.row());
    switch (role) {
    case CameraIdRole:
        return cam.id;
    case CameraNameRole:
        return cam.name;
    case CameraLocationRole:
        return cam.location;
    case CameraEnabledRole:
        return cam.enabled;
    case CameraRtspUrlRole:
        return cam.rtspUrl;
    case CameraSubRtspUrlRole:
        return cam.subRtspUrl;
    case CameraUsernameRole:
        return cam.username;
    case CameraRecordingRole:
        return cam.recording;
    case CameraSubRestreamUrlRole:
        return cam.subRestreamUrl;
    case CameraMainRestreamUrlRole:
        return cam.mainRestreamUrl;
    case CameraCreatedAtRole:
        return cam.createdAt;
    case CameraLiveRole:
        return cam.live;
    case CameraDesiredRecordingRole:
        return cam.desiredRecording;
    case CameraManufacturerRole:
        return cam.manufacturer;
    case CameraModelRole:
        return cam.model;
    case CameraMotionEnabledRole:
        return cam.motionEnabled;
    case CameraMotionModeRole:
        return cam.motionMode;
    case CameraLiveViewStreamRole:
        return cam.liveViewStream;
    default:
        return {};
    }
}

QHash<int, QByteArray> CameraModel::roleNames() const {
    return {
        {CameraIdRole, "cameraId"},
        {CameraNameRole, "cameraName"},
        {CameraLocationRole, "cameraLocation"},
        {CameraEnabledRole, "cameraEnabled"},
        {CameraRtspUrlRole, "cameraRtspUrl"},
        {CameraSubRtspUrlRole, "cameraSubRtspUrl"},
        {CameraUsernameRole, "cameraUsername"},
        {CameraRecordingRole, "cameraRecording"},
        {CameraSubRestreamUrlRole, "cameraSubRestreamUrl"},
        {CameraMainRestreamUrlRole, "cameraMainRestreamUrl"},
        {CameraCreatedAtRole, "cameraCreatedAt"},
        {CameraLiveRole, "cameraLive"},
        {CameraDesiredRecordingRole, "cameraDesiredRecording"},
        {CameraManufacturerRole, "cameraManufacturer"},
        {CameraModelRole, "cameraModel"},
        {CameraMotionEnabledRole, "cameraMotionEnabled"},
        {CameraMotionModeRole, "cameraMotionMode"},
        {CameraLiveViewStreamRole, "cameraLiveViewStream"},
    };
}

void CameraModel::refresh() {
    auto* client = m_siteManager->clientForSite(m_siteManager->activeSiteId());
    if (!client)
        return;
    if (!m_hasFetchedForClient)
        setLoading(true);
    const QString nodeId = client->nodeId();
    client->get("/cameras", this, [this, client, nodeId](QRestReply& reply) {
        setLoading(false);
        if (!reply.isSuccess())
            return;
        if (client == m_statusConnectedClient)
            m_hasFetchedForClient = true;
        const auto doc = reply.readJson();
        if (!doc || !doc->isArray())
            return;
        QList<CameraDto> cameras;
        for (const auto& val : doc->array()) {
            cameras.append(fromJson(val.toObject(), nodeId));
            RestreamAuth::bind(cameras.last().subRestreamUrl, client);
            RestreamAuth::bind(cameras.last().mainRestreamUrl, client);
        }
        // A reset makes every tile re-sync its stream, so skip it when
        // nothing in the list changed.
        if (cameras == m_cameras)
            return;
        beginResetModel();
        m_cameras = std::move(cameras);
        endResetModel();
    });
}

void CameraModel::createCamera(const QString& name, const QString& location, const QString& rtspUrl,
                               const QString& subRtspUrl, const QString& username,
                               const QString& password, bool enabled) {
    auto* client = m_siteManager->clientForSite(m_siteManager->activeSiteId());
    if (!client) {
        emit createCameraFailed(QStringLiteral("no active site session"));
        return;
    }
    QJsonObject obj;
    obj["name"] = name;
    obj["location"] = location;
    obj["rtsp_url"] = rtspUrl;
    obj["sub_rtsp_url"] = subRtspUrl;
    obj["username"] = username;
    obj["password"] = password;
    obj["enabled"] = enabled;
    client->post("/cameras", QJsonDocument(obj), this, [this](QRestReply& reply) {
        if (reply.isSuccess()) {
            refresh();
            emit createCameraSucceeded();
        } else {
            emit createCameraFailed(BackendClient::failureMessage(reply));
        }
    });
}

void CameraModel::updateCamera(const QString& id, const QString& name, const QString& location,
                               const QString& rtspUrl, const QString& subRtspUrl,
                               const QString& username, const QString& password, bool enabled) {
    auto* client = m_siteManager->clientForSite(m_siteManager->activeSiteId());
    if (!client)
        return;
    QJsonObject obj;
    obj["name"] = name;
    obj["location"] = location;
    obj["description"] = location;
    obj["rtsp_url"] = rtspUrl;
    obj["sub_rtsp_url"] = subRtspUrl;
    obj["username"] = username;
    obj["enabled"] = enabled;
    // Only include password in the patch if the user typed a new one.
    if (!password.isEmpty())
        obj["password"] = password;
    client->patch("/cameras/" + id, QJsonDocument(obj), this, [this](QRestReply& reply) {
        if (reply.isSuccess())
            refresh();
    });
}

void CameraModel::patchCamera(const QString& id, const QVariantMap& fields) {
    auto* client = m_siteManager->clientForSite(m_siteManager->activeSiteId());
    if (!client) {
        emit patchFailed(id, tr("Not connected to a site."));
        return;
    }
    client->patch("/cameras/" + id, QJsonDocument(QJsonObject::fromVariantMap(fields)), this,
                  [this, id](QRestReply& reply) {
                      if (!reply.isSuccess()) {
                          emit patchFailed(id, ApiError::fromReply(reply).text());
                          return;
                      }
                      const QJsonObject obj = QJsonDocument::fromJson(reply.readBody()).object();
                      const int i = cameraIndexById(id);
                      if (i >= 0 && obj.contains("id")) {
                          CameraDto cam = fromJson(obj, m_cameras.at(i).nodeId);
                          // The patch reply doesn't carry restream state.
                          cam.subRestreamUrl = m_cameras.at(i).subRestreamUrl;
                          cam.mainRestreamUrl = m_cameras.at(i).mainRestreamUrl;
                          m_cameras[i] = cam;
                          emit dataChanged(index(i), index(i));
                      }
                      emit patchSucceeded(id);
                  });
}

void CameraModel::fetchRetention(const QString& id) {
    auto* client = m_siteManager->clientForSite(m_siteManager->activeSiteId());
    if (!client)
        return;
    client->get("/cameras/" + id + "/retention-policy", this, [this, id](QRestReply& reply) {
        if (!reply.isSuccess()) {
            emit retentionFailed(id, ApiError::fromReply(reply).text());
            return;
        }
        const QJsonValue days = QJsonDocument::fromJson(reply.readBody())["retention_days"];
        emit retentionLoaded(id, days.isDouble() ? days.toInt() : -1);
    });
}

void CameraModel::setRetention(const QString& id, int days) {
    auto* client = m_siteManager->clientForSite(m_siteManager->activeSiteId());
    if (!client) {
        emit retentionFailed(id, tr("Not connected to a site."));
        return;
    }
    const QJsonObject body{{"retention_days", days < 0 ? QJsonValue() : QJsonValue(days)}};
    client->patch("/cameras/" + id + "/retention-policy", QJsonDocument(body), this,
                  [this, id](QRestReply& reply) {
                      if (!reply.isSuccess()) {
                          emit retentionFailed(id, ApiError::fromReply(reply).text());
                          return;
                      }
                      const QJsonValue d = QJsonDocument::fromJson(reply.readBody())["retention_days"];
                      emit retentionLoaded(id, d.isDouble() ? d.toInt() : -1);
                      emit retentionSaved(id, d.isDouble() ? d.toInt() : -1);
                  });
}

void CameraModel::deleteCamera(const QString& id) {
    auto* client = m_siteManager->clientForSite(m_siteManager->activeSiteId());
    if (!client)
        return;
    client->del("/cameras/" + id, this, [this, id](QRestReply& reply) {
        if (!reply.isSuccess()) {
            emit deleteFailed(id, ApiError::fromReply(reply).text());
            return;
        }
        for (int i = 0; i < m_cameras.size(); ++i) {
            if (m_cameras.at(i).id == id) {
                beginRemoveRows({}, i, i);
                m_cameras.removeAt(i);
                endRemoveRows();
                emit cameraDeleted(id);
                return;
            }
        }
    });
}

void CameraModel::setEnabled(const QString& id, bool enabled) {
    const int i = cameraIndexById(id);
    if (i < 0)
        return;

    // Optimistic update.
    m_cameras[i].enabled = enabled;
    const auto idx = index(i);
    emit dataChanged(idx, idx, {CameraEnabledRole});

    auto* client = m_siteManager->clientForSite(m_siteManager->activeSiteId());
    if (!client) {
        emit enableRollback(id, !enabled);
        return;
    }

    QJsonObject obj;
    obj["enabled"] = enabled;
    client->patch("/cameras/" + id, QJsonDocument(obj), this,
                  [this, id, enabled](QRestReply& reply) {
                      if (reply.isSuccess())
                          return;
                      // Roll back on failure.
                      const int j = cameraIndexById(id);
                      if (j >= 0) {
                          m_cameras[j].enabled = !enabled;
                          const auto jdx = index(j);
                          emit dataChanged(jdx, jdx, {CameraEnabledRole});
                      }
                      emit enableRollback(id, !enabled);
                  });
}

void CameraModel::fetchCamera(const QString& cameraId) {
    const CameraDto* cam = findCamera(cameraId);
    if (!cam)
        return;
    auto* client = m_siteManager->clientForNode(cam->nodeId);
    if (!client)
        return;
    client->get("/cameras/" + cameraId, this, [this, cameraId](QRestReply& reply) {
        if (!reply.isSuccess())
            return;
        const auto doc = reply.readJson();
        if (!doc || !doc->isObject())
            return;
        const bool isRecording = doc->object()["recording"].toBool();
        for (int i = 0; i < m_cameras.size(); ++i) {
            if (m_cameras.at(i).id != cameraId)
                continue;
            if (m_cameras.at(i).recording == isRecording)
                return;
            m_cameras[i].recording = isRecording;
            const auto idx = index(i);
            emit dataChanged(idx, idx, {CameraRecordingRole});
            emit recordingStateChanged(cameraId, isRecording);
            return;
        }
    });
}

void CameraModel::setSiteCameras(SiteCameraDirectory* directory) {
    m_siteCameras = directory;
    if (!directory)
        return;
    const auto key = [this](const QString& siteId, const QString& cameraId) {
        return CameraKey::make(siteId, cameraId, m_siteManager->activeSiteId());
    };
    connect(directory, &SiteCameraDirectory::recordingStateChanged, this,
            [this, key](const QString& siteId, const QString& cameraId, bool on) {
                emit recordingStateChanged(key(siteId, cameraId), on);
            });
    connect(directory, &SiteCameraDirectory::restreamStateChanged, this,
            [this, key](const QString& siteId, const QString& cameraId, const QString& url,
                        bool sub) { emit restreamStateChanged(key(siteId, cameraId), url, sub); });
    connect(directory, &SiteCameraDirectory::restreamStartFailed, this,
            [this, key](const QString& siteId, const QString& cameraId, bool sub) {
                emit restreamStartFailed(key(siteId, cameraId), sub);
            });
}

void CameraModel::startRecording(const QString& cameraId) {
    if (const auto other = CameraKey::split(cameraId); !other.siteId.isEmpty()) {
        if (m_siteCameras)
            m_siteCameras->setRecording(other.siteId, other.cameraId, true);
        return;
    }
    const CameraDto* cam = findCamera(cameraId);
    if (!cam)
        return;
    auto* client = m_siteManager->clientForNode(cam->nodeId);
    if (!client)
        return;
    client->post("/cameras/" + cameraId + "/recording/start", {}, this,
                 [this, cameraId](QRestReply& reply) {
                     if (reply.isSuccess())
                         setRecording(cameraId, true);
                     else
                         emit recordingFailed(cameraId, ApiError::fromReply(reply).text());
                 });
}

void CameraModel::stopRecording(const QString& cameraId) {
    if (const auto other = CameraKey::split(cameraId); !other.siteId.isEmpty()) {
        if (m_siteCameras)
            m_siteCameras->setRecording(other.siteId, other.cameraId, false);
        return;
    }
    const CameraDto* cam = findCamera(cameraId);
    if (!cam)
        return;
    auto* client = m_siteManager->clientForNode(cam->nodeId);
    if (!client)
        return;
    client->post("/cameras/" + cameraId + "/recording/stop", {}, this,
                 [this, cameraId](QRestReply& reply) {
                     if (reply.isSuccess())
                         setRecording(cameraId, false);
                     else
                         emit recordingFailed(cameraId, ApiError::fromReply(reply).text());
                 });
}

// Logs the BE's {"error": "..."} body since reply.errorString() is only
// QNetworkReply's transport-level text, which is empty for an ordinary
// non-2xx HTTP response like the BE's ApiError failures.
static QString describeFailure(QRestReply& reply) {
    const auto doc = reply.readJson();
    const QString message =
        doc && doc->isObject() ? doc->object().value("error").toString() : QString{};
    return QStringLiteral("HTTP %1%2")
        .arg(reply.httpStatus())
        .arg(message.isEmpty() ? QString{} : QStringLiteral(" - ") + message);
}

void CameraModel::startRestream(const QString& cameraId, bool sub) {
    if (const auto other = CameraKey::split(cameraId); !other.siteId.isEmpty()) {
        if (m_siteCameras)
            m_siteCameras->startRestream(other.siteId, other.cameraId, sub);
        return;
    }
    const CameraDto* cam = findCamera(cameraId);
    if (!cam) {
        qCDebug(lcLiveView) << "restream/start skipped for" << cameraId << ": camera not loaded";
        return;
    }
    auto* client = m_siteManager->clientForNode(cam->nodeId);
    if (!client) {
        qCDebug(lcLiveView) << "restream/start skipped for" << cameraId << ": no client for node";
        return;
    }
    // The sub restream needs a configured sub-stream; fall back to main rather
    // than failing outright for a camera with only one RTSP stream.
    const bool actualSub = sub && !cam->subRtspUrl.isEmpty();
    const QString path =
        "/cameras/" + cameraId + "/restream/start?quality=" + (actualSub ? "sub" : "main");
    qCDebug(lcLiveView) << "restream/start (" << (sub ? "sub" : "main") << ") sent for" << cameraId;
    LiveTiming::mark(cameraId, QStringLiteral("start request"));
    client->post(path, {}, this, [this, cameraId, sub](QRestReply& reply) {
        LiveTiming::mark(cameraId, QStringLiteral("start reply %1").arg(reply.httpStatus()));
        if (!reply.isSuccess()) {
            // No UI surface for this yet (see MatrixView's silent drag-drop/
            // tile-restore callers), so log it to make a "camera X won't show
            // live view" report diagnosable from the app's own output.
            qCWarning(lcLiveView) << "restream/start (" << (sub ? "sub" : "main") << ") failed for"
                                  << cameraId << ":" << describeFailure(reply);
            emit restreamStartFailed(cameraId, sub);
            return;
        }
        const auto doc = reply.readJson();
        if (!doc || !doc->isObject()) {
            emit restreamStartFailed(cameraId, sub);
            return;
        }
        const QString url = doc->object()["restream_url"].toString();
        const QString fingerprint = doc->object()["tls_fingerprint_sha256"].toString();
        qCDebug(lcLiveView) << "restream/start (" << (sub ? "sub" : "main") << ") ok for" << cameraId
                            << ":" << url;
        LiveTiming::bindUrl(url, cameraId);
        // Stored under the requested slot (sub=tile, main=full-screen)
        // regardless of whether the fallback above actually served it.
        setRestreamUrl(cameraId, url, sub, fingerprint);
    });
}

void CameraModel::stopRestream(const QString& cameraId, bool sub) {
    if (const auto other = CameraKey::split(cameraId); !other.siteId.isEmpty()) {
        if (m_siteCameras)
            m_siteCameras->stopRestream(other.siteId, other.cameraId, sub);
        return;
    }
    const CameraDto* cam = findCamera(cameraId);
    if (!cam)
        return;
    auto* client = m_siteManager->clientForNode(cam->nodeId);
    if (!client)
        return;
    // Must match startRestream()'s own fallback decision, or this would stop a
    // (never-started) sub restream while the actual main-quality one it fell
    // back to keeps running.
    const bool actualSub = sub && !cam->subRtspUrl.isEmpty();
    const QString path =
        "/cameras/" + cameraId + "/restream/stop?quality=" + (actualSub ? "sub" : "main");
    client->post(path, {}, this, [this, cameraId, sub](QRestReply& reply) {
        if (reply.isSuccess())
            setRestreamUrl(cameraId, QString{}, sub);
        else
            qWarning() << "CameraModel: restream/stop (" << (sub ? "sub" : "main") << ") failed for"
                       << cameraId << ":" << describeFailure(reply);
    });
}

void CameraModel::setRecording(const QString& cameraId, bool recording) {
    for (int i = 0; i < m_cameras.size(); ++i) {
        if (m_cameras.at(i).id == cameraId) {
            m_cameras[i].recording = recording;
            m_cameras[i].desiredRecording = recording;
            const auto idx = index(i);
            emit dataChanged(idx, idx, {CameraRecordingRole, CameraDesiredRecordingRole});
            emit recordingStateChanged(cameraId, recording);
            return;
        }
    }
}

void CameraModel::setRestreamUrl(const QString& cameraId, const QString& url, bool sub,
                                 const QString& fingerprint) {
    for (int i = 0; i < m_cameras.size(); ++i) {
        if (m_cameras.at(i).id == cameraId) {
            RestreamAuth::bind(url, m_siteManager->clientForNode(m_cameras.at(i).nodeId), fingerprint);
            const int role = sub ? CameraSubRestreamUrlRole : CameraMainRestreamUrlRole;
            if (sub)
                m_cameras[i].subRestreamUrl = url;
            else
                m_cameras[i].mainRestreamUrl = url;
            const auto idx = index(i);
            emit dataChanged(idx, idx, {role});
            emit restreamStateChanged(cameraId, url, sub);
            return;
        }
    }
}

const CameraDto* CameraModel::findCamera(const QString& id) const {
    for (const auto& cam : m_cameras)
        if (cam.id == id)
            return &cam;
    return nullptr;
}

QVariantMap CameraModel::cameraById(const QString& id) const {
    if (const auto other = CameraKey::split(id); !other.siteId.isEmpty())
        return m_siteCameras ? m_siteCameras->camera(other.siteId, other.cameraId) : QVariantMap();
    for (const auto& cam : m_cameras) {
        if (cam.id != id)
            continue;
        QVariantMap map;
        map["cameraId"] = cam.id;
        map["cameraName"] = cam.name;
        map["cameraLocation"] = cam.location;
        map["cameraEnabled"] = cam.enabled;
        map["cameraRtspUrl"] = cam.rtspUrl;
        map["cameraSubRtspUrl"] = cam.subRtspUrl;
        map["cameraUsername"] = cam.username;
        map["cameraRecording"] = cam.recording;
        map["cameraSubRestreamUrl"] = cam.subRestreamUrl;
        map["cameraMainRestreamUrl"] = cam.mainRestreamUrl;
        map["cameraLive"] = cam.live;
        map["cameraDesiredRecording"] = cam.desiredRecording;
        map["cameraManufacturer"] = cam.manufacturer;
        map["cameraModel"] = cam.model;
        map["cameraMotionEnabled"] = cam.motionEnabled;
        map["cameraMotionMode"] = cam.motionMode;
        map["cameraLiveViewStream"] = cam.liveViewStream;
        return map;
    }
    return {};
}

int CameraModel::cameraIndexById(const QString& id) const {
    for (int i = 0; i < m_cameras.size(); ++i)
        if (m_cameras.at(i).id == id)
            return i;
    return -1;
}

QString CameraModel::nextDuplicateName(const QString& baseName) const {
    auto nameTaken = [this](const QString& name) {
        for (const auto& cam : m_cameras)
            if (cam.name == name)
                return true;
        return false;
    };
    int n = 2;
    QString candidate = baseName + QStringLiteral(" %1").arg(n);
    while (nameTaken(candidate))
        candidate = baseName + QStringLiteral(" %1").arg(++n);
    return candidate;
}

void CameraModel::setSiteFacts(SiteFacts* facts) {
    m_siteFacts = facts;
}

QVariantList CameraModel::searchableEntries() const {
    QVariantList out;
    out.reserve(m_cameras.size());
    const QString active = m_siteManager ? m_siteManager->activeSiteId() : QString();
    const bool otherSites = m_siteCameras && m_siteCameras->hasOtherSites();
    // With several sites each camera carries its site's badge.
    const auto badge = [this, otherSites](QVariantMap entry, const QString& siteId) {
        const bool show = otherSites && m_siteFacts && !m_siteFacts->shortCode(siteId).isEmpty();
        entry.insert(QStringLiteral("siteCode"), show ? m_siteFacts->shortCode(siteId) : QString());
        entry.insert(QStringLiteral("siteColor"), show ? m_siteFacts->color(siteId) : QColor());
        return entry;
    };
    for (const auto& cam : m_cameras) {
        out.append(badge(QVariantMap{
            {"id", cam.id},
            {"name", cam.name},
            {"subtitle", cam.location},
        }, active));
    }
    if (otherSites) {
        for (const QVariant& v : m_siteCameras->searchableEntries()) {
            const QVariantMap cam = v.toMap();
            const QString siteId = cam.value("siteId").toString();
            out.append(badge(QVariantMap{
                {"id", CameraKey::make(siteId, cam.value("cameraId").toString(), active)},
                {"name", cam.value("name")},
                {"subtitle", cam.value("siteName")},
            }, siteId));
        }
    }
    return out;
}

void CameraModel::insertTestCamera(const QString& id, const QString& name, bool recording) {
    CameraDto cam;
    cam.id = id;
    cam.name = name;
    cam.enabled = true;
    cam.recording = recording;
    beginInsertRows({}, m_cameras.size(), m_cameras.size());
    m_cameras.append(cam);
    endInsertRows();
}

void CameraModel::insertTestCameraFrom(const QVariantMap& json) {
    beginInsertRows({}, m_cameras.size(), m_cameras.size());
    m_cameras.append(fromJson(QJsonObject::fromVariantMap(json), QString()));
    endInsertRows();
}

void CameraModel::setRestreamUrlForTest(const QString& cameraId, const QString& url, bool sub) {
    setRestreamUrl(cameraId, url, sub);
}

void CameraModel::clearTestCameras() {
    beginResetModel();
    m_cameras.clear();
    endResetModel();
}

CameraDto CameraModel::fromJson(const QJsonObject& obj, const QString& nodeId) {
    CameraDto cam;
    cam.id = obj["id"].toString();
    cam.name = obj["name"].toString();
    // Older servers call it location, newer ones description.
    cam.location = obj["description"].isString() ? obj["description"].toString()
                                                 : obj["location"].toString();
    cam.rtspUrl = obj["rtsp_url"].toString();
    cam.subRtspUrl = obj["sub_rtsp_url"].toString();
    cam.username = obj["username"].toString();
    cam.enabled = obj["enabled"].toBool();
    cam.recording = obj["recording"].toBool();
    cam.subRestreamUrl = obj["sub_restream_url"].toString();
    cam.mainRestreamUrl = obj["main_restream_url"].toString();
    cam.createdAt = epochSecondsFromJson(obj["created_at"]);
    cam.nodeId = nodeId;
    cam.live = obj["live"].toBool(cam.recording);
    cam.desiredRecording = obj["desired_recording"].toBool(cam.recording);
    cam.manufacturer = obj["manufacturer"].toString();
    cam.model = obj["model"].toString();
    cam.motionEnabled = obj["motion_detection_enabled"].toBool();
    cam.motionMode = obj["motion_detection_mode"].toString(QStringLiteral("keyframes"));
    cam.liveViewStream = obj["live_view_stream"].toString(QStringLiteral("sub"));
    return cam;
}

void CameraModel::setAuthRejected(bool v) {
    if (m_authRejected == v)
        return;
    m_authRejected = v;
    emit authRejectedChanged();
}

void CameraModel::setLoading(bool v) {
    if (m_loading == v)
        return;
    m_loading = v;
    emit loadingChanged();
}
