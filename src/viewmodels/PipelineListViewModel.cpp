// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "PipelineListViewModel.h"
#include "PipelineModel.h"
#include "RunModel.h"

#include <QDateTime>

QVariant PipelineRunRows::data(const QModelIndex& index, int role) const {
    if (role == TimeTextRole)
        return timeText(QIdentityProxyModel::data(index, RunModel::RunTriggeredAtRole).toLongLong());
    if (role == DurationTextRole)
        return durationText(
            QIdentityProxyModel::data(index, RunModel::RunTriggeredAtRole).toLongLong(),
            QIdentityProxyModel::data(index, RunModel::RunCompletedAtRole).toLongLong());
    return QIdentityProxyModel::data(index, role);
}

QHash<int, QByteArray> PipelineRunRows::roleNames() const {
    QHash<int, QByteArray> names = QIdentityProxyModel::roleNames();
    names.insert(TimeTextRole, "runTimeText");
    names.insert(DurationTextRole, "runDurationText");
    return names;
}

QString PipelineRunRows::timeText(qint64 epochSeconds) {
    if (epochSeconds <= 0)
        return QStringLiteral("—");
    return QDateTime::fromSecsSinceEpoch(epochSeconds).toLocalTime().toString(QStringLiteral("hh:mm:ss"));
}

QString PipelineRunRows::durationText(qint64 startSeconds, qint64 endSeconds) {
    if (startSeconds <= 0 || endSeconds <= 0)
        return QStringLiteral("—");
    const qint64 seconds = endSeconds - startSeconds;
    if (seconds < 60)
        return QStringLiteral("%1s").arg(seconds);
    const qint64 minutes = seconds / 60;
    const qint64 rest = seconds % 60;
    return rest > 0 ? QStringLiteral("%1m %2s").arg(minutes).arg(rest)
                    : QStringLiteral("%1m").arg(minutes);
}

PipelineListViewModel::PipelineListViewModel(QObject* parent) : QObject(parent) {}

PipelineListViewModel::~PipelineListViewModel() {
    // RunModel polls only for a screen that shows runs.
    if (m_runs)
        m_runs->stopPolling();
}

void PipelineListViewModel::setPipelines(PipelineModel* pipelines) {
    if (m_pipelines == pipelines)
        return;
    if (m_pipelines)
        disconnect(m_pipelines, nullptr, this, nullptr);
    m_pipelines = pipelines;
    if (pipelines) {
        connect(pipelines, &PipelineModel::enableConfirmed, this,
                &PipelineListViewModel::finishToggling);
        connect(pipelines, &PipelineModel::enableRollback, this,
                [this](const QString& id, bool, const QString& message) {
                    finishToggling(id);
                    emit enableFailed(message);
                });
        connect(pipelines, &PipelineModel::triggered, this, &PipelineListViewModel::runQueued);
        connect(pipelines, &PipelineModel::updatePipelineFailed, this,
                &PipelineListViewModel::updateFailed);
    }
    emit pipelinesChanged();
}

void PipelineListViewModel::setRuns(RunModel* runs) {
    if (m_runs == runs)
        return;
    m_runs = runs;
    m_runRows.setSourceModel(runs);
    emit runsChanged();
}

void PipelineListViewModel::setExpandedId(const QString& id) {
    if (m_expandedId == id)
        return;
    m_expandedId = id;
    // Only one pipeline's runs are on screen, and RunModel polls one pipeline.
    if (m_runs) {
        if (id.isEmpty())
            m_runs->stopPolling();
        else
            m_runs->startPolling(id);
    }
    emit expandedIdChanged();
}

void PipelineListViewModel::toggleExpanded(const QString& id) {
    setExpandedId(m_expandedId == id ? QString() : id);
}

void PipelineListViewModel::setEnabled(const QString& id, bool enabled) {
    if (!m_pipelines || m_togglingIds.contains(id))
        return;
    m_togglingIds.append(id);
    emit togglingIdsChanged();
    m_pipelines->setEnabled(id, enabled);
}

void PipelineListViewModel::trigger(const QString& id, const QVariantMap& params) {
    if (m_pipelines)
        m_pipelines->triggerPipeline(id, params);
}

void PipelineListViewModel::componentComplete() {
    if (m_pipelines)
        m_pipelines->refresh();
}

void PipelineListViewModel::finishToggling(const QString& id) {
    if (m_togglingIds.removeAll(id) > 0)
        emit togglingIdsChanged();
}
