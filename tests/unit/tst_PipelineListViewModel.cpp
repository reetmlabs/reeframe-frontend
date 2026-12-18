// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "BackendClient.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "PipelineListViewModel.h"
#include "PipelineModel.h"
#include "RunModel.h"
#include "SiteManager.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestPipelineListViewModel : public QObject {
    Q_OBJECT

  private slots:
    void initTestCase() {
        m_db = new AppDatabase(this);
        m_coordinators = new CoordinatorManager(m_db, this);
        m_sites = new SiteManager(m_db, m_coordinators, this);
        // Answers every request with 200, like a backend that takes them.
        m_backend = new FakeBackendServer(true, this);
        const QString siteId = m_sites->addSite(QStringLiteral("Unit Site"));
        m_sites->addNode(siteId, m_backend->url());
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(siteId));
        m_sites->clientForSite(siteId)->restoreSession(QStringLiteral("admin"),
                                                       QStringLiteral("token"),
                                                       QStringLiteral("refresh"));
    }

    void init() {
        m_pipelines = new PipelineModel(m_sites, this);
        m_pipelines->insertTestPipeline(QStringLiteral("p1"), QStringLiteral("Motion Clips"));
        m_runs = new RunModel(m_sites, this);
        m_vm = new PipelineListViewModel(this);
        m_vm->setPipelines(m_pipelines);
        m_vm->setRuns(m_runs);
    }

    void cleanup() {
        delete m_vm;
        delete m_runs;
        delete m_pipelines;
    }

    void runTimesAreFormatted() {
        QCOMPARE(PipelineRunRows::timeText(0), QStringLiteral("—"));
        QCOMPARE(PipelineRunRows::timeText(1797605867), QStringLiteral("14:57:47"));
        QCOMPARE(PipelineRunRows::durationText(100, 0), QStringLiteral("—"));
        QCOMPARE(PipelineRunRows::durationText(100, 112), QStringLiteral("12s"));
        QCOMPARE(PipelineRunRows::durationText(100, 225), QStringLiteral("2m 5s"));
        QCOMPARE(PipelineRunRows::durationText(100, 280), QStringLiteral("3m"));
    }

    void runRowsCarryTheFormattedRoles() {
        m_runs->insertTestRun(QStringLiteral("r1"), QStringLiteral("failed"), QString(), {});
        QAbstractItemModel* rows = m_vm->runRows();
        QCOMPARE(rows->rowCount(), 1);
        QCOMPARE(rows->index(0, 0).data(PipelineRunRows::TimeTextRole).toString(),
                 QStringLiteral("—"));
        QCOMPARE(rows->roleNames().value(PipelineRunRows::DurationTextRole), "runDurationText");
        QCOMPARE(rows->index(0, 0).data(RunModel::RunStatusRole).toString(), QStringLiteral("failed"));
    }

    void expandingTogglesBetweenPipelines() {
        QSignalSpy spy(m_vm, &PipelineListViewModel::expandedIdChanged);
        m_vm->toggleExpanded(QStringLiteral("p1"));
        QCOMPARE(m_vm->expandedId(), QStringLiteral("p1"));
        m_vm->toggleExpanded(QStringLiteral("p2"));
        QCOMPARE(m_vm->expandedId(), QStringLiteral("p2"));
        m_vm->toggleExpanded(QStringLiteral("p2"));
        QCOMPARE(m_vm->expandedId(), QString());
        QCOMPARE(spy.count(), 3);
    }

    void aSwitchWaitsForTheBackendAndThenWorksAgain() {
        QSignalSpy failed(m_vm, &PipelineListViewModel::enableFailed);
        m_vm->setEnabled(QStringLiteral("p1"), true);
        QCOMPARE(m_vm->togglingIds(), QStringList{QStringLiteral("p1")});
        QTRY_VERIFY(m_vm->togglingIds().isEmpty());
        QCOMPARE(failed.count(), 0);
    }

    void aRefusedSwitchReportsWhy() {
        QSignalSpy failed(m_vm, &PipelineListViewModel::enableFailed);
        emit m_pipelines->enableRollback(QStringLiteral("p1"), false, QStringLiteral("HTTP 409"));
        QCOMPARE(failed.count(), 1);
        QCOMPARE(failed.first().first().toString(), QStringLiteral("HTTP 409"));
    }

    void modelSignalsAreForwarded() {
        QSignalSpy queued(m_vm, &PipelineListViewModel::runQueued);
        QSignalSpy updateFailed(m_vm, &PipelineListViewModel::updateFailed);
        emit m_pipelines->triggered(QStringLiteral("p1"));
        emit m_pipelines->updatePipelineFailed(QStringLiteral("name taken"));
        QCOMPARE(queued.count(), 1);
        QCOMPARE(updateFailed.first().first().toString(), QStringLiteral("name taken"));
    }

  private:
    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;
    FakeBackendServer* m_backend = nullptr;
    PipelineModel* m_pipelines = nullptr;
    RunModel* m_runs = nullptr;
    PipelineListViewModel* m_vm = nullptr;
};

int main(int argc, char** argv) {
    // The app database goes to a directory that is removed afterwards, and
    // times are formatted in UTC.
    QTemporaryDir data;
    qputenv("XDG_DATA_HOME", data.path().toUtf8());
    qputenv("TZ", "UTC");
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Unit Tests"));
    TestPipelineListViewModel test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_PipelineListViewModel.moc"
