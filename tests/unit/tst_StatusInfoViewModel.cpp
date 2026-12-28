// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "CameraModel.h"
#include "CoordinatorManager.h"
#include "SiteManager.h"
#include "StatusInfoViewModel.h"
#include "VideoSinkRegistry.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

class TestStatusInfoViewModel : public QObject {
    Q_OBJECT

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Status Tests"));
        m_db = new AppDatabase(this);
        m_coordinators = new CoordinatorManager(m_db, this);
        m_sites = new SiteManager(m_db, m_coordinators, this);
    }

    void init() {
        m_cameras = new CameraModel(m_sites, this);
        m_cameras->clearTestCameras();
        m_sinks = new VideoSinkRegistry(this);
        m_vm = new StatusInfoViewModel(m_sites, m_cameras, m_sinks, this);
    }

    void cleanup() {
        delete m_vm;
        delete m_sinks;
        delete m_cameras;
    }

    void noSiteIsAWarning() {
        if (!m_sites->activeSiteId().isEmpty())
            QSKIP("a site is configured in this profile");
        QCOMPARE(m_vm->siteText(), QStringLiteral("Not connected to a site"));
        QCOMPARE(m_vm->siteState(), QStringLiteral("warning"));
    }

    void countsRecordingCameras() {
        QCOMPARE(m_vm->recordingText(), QStringLiteral("No cameras"));
        QCOMPARE(m_vm->recordingState(), QString());

        QSignalSpy spy(m_vm, &StatusInfoViewModel::camerasChanged);
        m_cameras->insertTestCamera(QStringLiteral("a"), QStringLiteral("Lobby"), true);
        m_cameras->insertTestCamera(QStringLiteral("b"), QStringLiteral("Gate"), true);
        QCOMPARE(m_vm->recordingText(), QStringLiteral("All 2 cameras recording"));
        QCOMPARE(m_vm->recordingState(), QStringLiteral("ok"));

        m_cameras->insertTestCamera(QStringLiteral("c"), QStringLiteral("Yard"), false);
        QCOMPARE(m_vm->recordingText(), QStringLiteral("1 camera not recording"));
        QCOMPARE(m_vm->recordingState(), QStringLiteral("danger"));
        QVERIFY(spy.count() >= 3);
    }

    void countsStreamsOnScreen() {
        QCOMPARE(m_vm->streamsText(), QStringLiteral("0 / 32 streams"));
        QSignalSpy spy(m_vm, &StatusInfoViewModel::streamsChanged);
        QObject sink;
        m_sinks->registerSink(QStringLiteral("a"), &sink);
        QCOMPARE(m_vm->streamsText(), QStringLiteral("1 / 32 streams"));
        m_sinks->unregisterSink(QStringLiteral("a"), &sink);
        QCOMPARE(m_vm->streamsText(), QStringLiteral("0 / 32 streams"));
        QCOMPARE(spy.count(), 2);
    }

    void aCameraInTwoWindowsCountsTwice() {
        QObject tile, window;
        m_sinks->registerSink(QStringLiteral("a"), &tile);
        m_sinks->registerSink(QStringLiteral("a"), &window);
        QCOMPARE(m_vm->streamsText(), QStringLiteral("2 / 32 streams"));
        QCOMPARE(m_sinks->sinkFor(QStringLiteral("a")), &window);
        // Closing the window leaves the tile's stream registered.
        m_sinks->unregisterSink(QStringLiteral("a"), &window);
        QCOMPARE(m_sinks->sinkFor(QStringLiteral("a")), &tile);
        QCOMPARE(m_vm->streamsText(), QStringLiteral("1 / 32 streams"));
        m_sinks->unregisterSink(QStringLiteral("a"), &tile);
        QVERIFY(!m_sinks->sinkFor(QStringLiteral("a")));
    }

    void noExportWithoutModel() {
        QVERIFY(!m_vm->exportRunning());
        QVERIFY(m_vm->exportText().isEmpty());
        QVERIFY(!m_vm->clockText().isEmpty());
    }

  private:
    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;
    CameraModel* m_cameras = nullptr;
    VideoSinkRegistry* m_sinks = nullptr;
    StatusInfoViewModel* m_vm = nullptr;
};

QTEST_GUILESS_MAIN(TestStatusInfoViewModel)
#include "tst_StatusInfoViewModel.moc"
