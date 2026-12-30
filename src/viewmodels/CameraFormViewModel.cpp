// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "CameraFormViewModel.h"
#include "CameraModel.h"
#include "QmlInstance.h"
#include <QRegularExpression>
#include <QUrl>

CameraFormViewModel::CameraFormViewModel(QObject* parent) : QObject(parent) {
    setModel(QmlInstance<CameraModel>::find());
}

void CameraFormViewModel::setModel(CameraModel* model) {
    if (m_model)
        disconnect(m_model, nullptr, this, nullptr);
    m_model = model;
    if (!m_model)
        return;
    connect(m_model, &QAbstractItemModel::dataChanged, this, [this] {
        // A change from elsewhere shows unless the user is editing.
        if (!dirty() && m_pending == 0)
            load();
        else
            emit formChanged();
    });
    connect(m_model, &QAbstractItemModel::modelReset, this, [this] {
        if (!dirty() && m_pending == 0)
            load();
    });
    connect(m_model, &CameraModel::retentionLoaded, this, [this](const QString& id, int days) {
        if (id != m_id)
            return;
        const bool wasDirty = dirty();
        m_saved.retentionDays = days;
        if (!wasDirty)
            m_edit.retentionDays = days;
        if (days > 0)
            m_lastDays = days;
        m_retentionKnown = true;
        emit formChanged();
    });
    connect(m_model, &CameraModel::retentionSaved, this, [this](const QString& id) {
        if (id == m_id && m_pending > 0)
            finishOne({});
    });
    connect(m_model, &CameraModel::patchSucceeded, this, [this](const QString& id) {
        if (id == m_id && m_pending > 0)
            finishOne({});
    });
    connect(m_model, &CameraModel::patchFailed, this, [this](const QString& id, const QString& message) {
        if (id == m_id && m_pending > 0)
            finishOne(message);
    });
    connect(m_model, &CameraModel::retentionFailed, this,
            [this](const QString& id, const QString& message) {
                if (id == m_id && m_pending > 0)
                    finishOne(message);
            });
    connect(m_model, &CameraModel::recordingStateChanged, this, [this](const QString& id, bool) {
        if (id == m_id && m_pending > 0)
            finishOne({});
    });
    connect(m_model, &CameraModel::recordingFailed, this,
            [this](const QString& id, const QString& message) {
                if (id == m_id && m_pending > 0)
                    finishOne(message);
            });
    load();
}

void CameraFormViewModel::setCameraId(const QString& id) {
    if (m_id == id)
        return;
    m_id = id;
    m_retentionKnown = false;
    m_pending = 0;
    load();
    emit cameraIdChanged();
    if (m_model && !id.isEmpty())
        m_model->fetchRetention(id);
}

bool CameraFormViewModel::hasCamera() const {
    return m_model && !m_id.isEmpty() && m_model->cameraIndexById(m_id) >= 0;
}

void CameraFormViewModel::load(bool keepEdits) {
    Values v;
    if (hasCamera()) {
        const QVariantMap c = m_model->cameraById(m_id);
        v.name = c.value("cameraName").toString();
        v.location = c.value("cameraLocation").toString();
        v.enabled = c.value("cameraEnabled").toBool();
        v.rtspUrl = c.value("cameraRtspUrl").toString();
        v.subRtspUrl = c.value("cameraSubRtspUrl").toString();
        v.username = c.value("cameraUsername").toString();
        v.liveMain = c.value("cameraLiveViewStream").toString() == QLatin1String("main");
        v.motion = c.value("cameraMotionEnabled").toBool();
        v.motionFull = c.value("cameraMotionMode").toString() == QLatin1String("full");
        v.recording = c.value("cameraDesiredRecording").toBool();
    }
    v.retentionDays = m_saved.retentionDays;
    if (!m_retentionKnown)
        v.retentionDays = -1;
    m_saved = v;
    if (!keepEdits) {
        m_edit = v;
        m_password.clear();
    }
    m_error.clear();
    emit formChanged();
}

QString CameraFormViewModel::title() const {
    return hasCamera() ? m_saved.name : QString();
}

QString CameraFormViewModel::subtitle() const {
    if (!hasCamera())
        return {};
    const QVariantMap c = m_model->cameraById(m_id);
    const QString model = QStringList{c.value("cameraManufacturer").toString(),
                                      c.value("cameraModel").toString()}
                              .join(QLatin1Char(' '))
                              .trimmed();
    const QString host = QUrl(m_saved.rtspUrl).host();
    return QStringList{model, host}.filter(QRegularExpression(QStringLiteral("\\S"))).join(QStringLiteral(", "));
}

void CameraFormViewModel::setRetentionIndex(int v) {
    set(m_edit.retentionDays, v == 0 ? -1 : m_lastDays);
}

void CameraFormViewModel::setRetentionDays(int v) {
    if (v < 1)
        return;
    m_lastDays = v;
    set(m_edit.retentionDays, v);
}

bool CameraFormViewModel::isRtsp(const QString& url) {
    const QUrl u(url.trimmed());
    return u.isValid() && (u.scheme() == QLatin1String("rtsp") || u.scheme() == QLatin1String("rtsps")) &&
           !u.host().isEmpty();
}

QString CameraFormViewModel::nameError() const {
    return m_edit.name.trimmed().isEmpty() ? tr("Enter a name") : QString();
}

QString CameraFormViewModel::rtspError() const {
    return isRtsp(m_edit.rtspUrl) ? QString() : tr("Enter an RTSP address, e.g. rtsp://192.168.1.20/main");
}

QString CameraFormViewModel::subRtspError() const {
    return m_edit.subRtspUrl.trimmed().isEmpty() || isRtsp(m_edit.subRtspUrl)
               ? QString()
               : tr("Enter an RTSP address or leave it empty");
}

bool CameraFormViewModel::dirty() const {
    return hasCamera() && (!(m_edit == m_saved) || !m_password.isEmpty());
}

bool CameraFormViewModel::canSave() const {
    return dirty() && m_pending == 0 && nameError().isEmpty() && rtspError().isEmpty() &&
           subRtspError().isEmpty();
}

QString CameraFormViewModel::recordingNote() const {
    if (!hasCamera())
        return {};
    const QVariantMap c = m_model->cameraById(m_id);
    if (!c.value("cameraEnabled").toBool())
        return tr("Disabled: not recording or showing live video.");
    if (c.value("cameraDesiredRecording").toBool() && !c.value("cameraRecording").toBool())
        return tr("Can't record right now. The server keeps trying to reach the camera.");
    return {};
}

void CameraFormViewModel::save() {
    if (!canSave() || !m_model)
        return;
    QVariantMap patch;
    auto add = [&patch](const char* key, const QVariant& now, const QVariant& before) {
        if (now != before)
            patch.insert(QLatin1String(key), now);
    };
    add("name", m_edit.name.trimmed(), m_saved.name);
    add("description", m_edit.location.trimmed(), m_saved.location);
    add("enabled", m_edit.enabled, m_saved.enabled);
    add("rtsp_url", m_edit.rtspUrl.trimmed(), m_saved.rtspUrl);
    add("sub_rtsp_url", m_edit.subRtspUrl.trimmed(), m_saved.subRtspUrl);
    add("username", m_edit.username, m_saved.username);
    add("live_view_stream", m_edit.liveMain ? "main" : "sub", m_saved.liveMain ? "main" : "sub");
    add("motion_detection_enabled", m_edit.motion, m_saved.motion);
    add("motion_detection_mode", m_edit.motionFull ? "full" : "keyframes",
        m_saved.motionFull ? "full" : "keyframes");
    if (!m_password.isEmpty())
        patch.insert(QStringLiteral("password"), m_password);

    m_error.clear();
    const bool recording = m_edit.recording != m_saved.recording;
    const bool retention = m_edit.retentionDays != m_saved.retentionDays;
    m_pending = (patch.isEmpty() ? 0 : 1) + (recording ? 1 : 0) + (retention ? 1 : 0);
    // The edit becomes what is saved; a failure says so and reloads.
    const Values edit = m_edit;
    m_saved = edit;
    m_password.clear();
    emit formChanged();
    if (!patch.isEmpty())
        m_model->patchCamera(m_id, patch);
    if (recording) {
        if (edit.recording)
            m_model->startRecording(m_id);
        else
            m_model->stopRecording(m_id);
    }
    if (retention)
        m_model->setRetention(m_id, edit.retentionDays);
}

void CameraFormViewModel::finishOne(const QString& error) {
    if (!error.isEmpty())
        m_error = error;
    if (--m_pending > 0) {
        emit formChanged();
        return;
    }
    const QString failed = m_error;
    // Whatever was typed while saving stays in the form.
    load(dirty());
    if (!failed.isEmpty()) {
        m_error = failed;
        if (m_model)
            m_model->fetchRetention(m_id);
        emit formChanged();
        return;
    }
    emit saved();
}

void CameraFormViewModel::revert() {
    m_edit = m_saved;
    m_password.clear();
    m_error.clear();
    emit formChanged();
}
