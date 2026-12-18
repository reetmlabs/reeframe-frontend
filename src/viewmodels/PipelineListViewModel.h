// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QIdentityProxyModel>
#include <QObject>
#include <QPointer>
#include <QQmlParserStatus>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class PipelineModel;
class RunModel;

// RunModel's rows with their start time and duration as text.
class PipelineRunRows : public QIdentityProxyModel {
    Q_OBJECT
    QML_ANONYMOUS
  public:
    enum Role {
        // "hh:mm:ss" in local time, or "—".
        TimeTextRole = Qt::UserRole + 100,
        // "12s", "2m 5s", "3m", or "—" while the run hasn't finished.
        DurationTextRole,
    };
    Q_ENUM(Role)

    using QIdentityProxyModel::QIdentityProxyModel;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    static QString timeText(qint64 epochSeconds);
    static QString durationText(qint64 startSeconds, qint64 endSeconds);
};

// The Pipelines screen: which pipeline is expanded, whose runs it then
// polls, and the enable switches waiting for the backend's answer.
class PipelineListViewModel : public QObject, public QQmlParserStatus {
    Q_OBJECT
    QML_ELEMENT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(PipelineModel* pipelines READ pipelines WRITE setPipelines NOTIFY pipelinesChanged)
    Q_PROPERTY(RunModel* runs READ runs WRITE setRuns NOTIFY runsChanged)
    // The expanded pipeline, or "" when none is.
    Q_PROPERTY(QString expandedId READ expandedId WRITE setExpandedId NOTIFY expandedIdChanged)
    // The expanded pipeline's runs, newest first.
    Q_PROPERTY(QAbstractItemModel* runRows READ runRows CONSTANT)
    // Pipelines whose enable switch waits for the backend.
    Q_PROPERTY(QStringList togglingIds READ togglingIds NOTIFY togglingIdsChanged)

  public:
    explicit PipelineListViewModel(QObject* parent = nullptr);
    ~PipelineListViewModel() override;

    PipelineModel* pipelines() const { return m_pipelines; }
    void setPipelines(PipelineModel* pipelines);
    RunModel* runs() const { return m_runs; }
    void setRuns(RunModel* runs);
    QString expandedId() const { return m_expandedId; }
    void setExpandedId(const QString& id);
    QAbstractItemModel* runRows() { return &m_runRows; }
    QStringList togglingIds() const { return m_togglingIds; }

    // Expands the pipeline, or collapses it when it already is.
    Q_INVOKABLE void toggleExpanded(const QString& id);
    // Turns a pipeline on or off. Its switch waits until the backend answers.
    Q_INVOKABLE void setEnabled(const QString& id, bool enabled);
    Q_INVOKABLE void trigger(const QString& id, const QVariantMap& params);

    void classBegin() override {}
    // Loads the pipelines once the screen is built.
    void componentComplete() override;

  signals:
    void pipelinesChanged();
    void runsChanged();
    void expandedIdChanged();
    void togglingIdsChanged();
    // A run of the pipeline was queued.
    void runQueued();
    // The backend refused to turn a pipeline on or off.
    void enableFailed(const QString& message);
    void updateFailed(const QString& message);

  private:
    void finishToggling(const QString& id);

    QPointer<PipelineModel> m_pipelines;
    QPointer<RunModel> m_runs;
    QString m_expandedId;
    QStringList m_togglingIds;
    PipelineRunRows m_runRows;
};
