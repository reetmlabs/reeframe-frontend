// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "CameraModel.h"
#include "CommandCatalog.h"
#include "CommandRegistry.h"
#include "CoordinatorManager.h"
#include "MatrixViewModel.h"
#include "QmlInstance.h"
#include "SiteManager.h"
#include "TileActions.h"
#include "TileLayoutModel.h"
#include "TimelineController.h"
#include "ToastHub.h"
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUuid>

class TestTileActions : public QObject {
    Q_OBJECT

    AppDatabase* m_db = nullptr;
    SiteManager* m_sites = nullptr;
    CommandRegistry* m_commands = nullptr;
    TimelineController* m_timeline = nullptr;
    ToastHub* m_toasts = nullptr;
    CameraModel* m_cameras = nullptr;
    TileLayoutModel* m_layout = nullptr;
    MatrixViewModel* m_tiles = nullptr;
    TileActions* m_actions = nullptr;
    QString m_tile;

  private slots:
    void initTestCase() {
        m_db = new AppDatabase(this);
        m_sites = new SiteManager(m_db, new CoordinatorManager(m_db, this), this);
        m_commands = new CommandRegistry(this);
        addDefaultCommands(m_commands);
        m_commands->setActiveScopes({QStringLiteral("live")});
        QmlInstance<CommandRegistry>::set(m_commands);
        m_timeline = new TimelineController(this);
        QmlInstance<TimelineController>::set(m_timeline);
        m_toasts = new ToastHub(this);
        QmlInstance<ToastHub>::set(m_toasts);
    }

    void init() {
        m_cameras = new CameraModel(m_sites, this);
        m_cameras->insertTestCamera(QStringLiteral("cam-front"), QStringLiteral("Front Door"), true);
        m_layout = new TileLayoutModel(m_db, this);
        m_layout->setActiveSiteId(QUuid::createUuid().toString(QUuid::WithoutBraces));
        m_tiles = new MatrixViewModel(this);
        m_tiles->setCameras(m_cameras);
        m_tiles->setTileLayout(m_layout);
        m_tile = m_layout->addTile();
        m_layout->assignCamera(m_tile, QStringLiteral("cam-front"));
        m_actions = new TileActions(this);
        m_actions->setTiles(m_tiles);
    }

    void cleanup() {
        delete m_actions;
        delete m_tiles;
        delete m_layout;
        delete m_cameras;
        m_timeline->goLive();
    }

    void theTileKeysWaitForACurrentTile() {
        QVERIFY(!m_commands->isEnabled(QStringLiteral("tile.snapshot")));
        QCOMPARE(m_commands->disabledReason(QStringLiteral("tile.remove")),
                 QStringLiteral("Click a tile first"));
        m_actions->setCurrentTileId(m_tile);
        QVERIFY(m_commands->isEnabled(QStringLiteral("tile.snapshot")));
        QVERIFY(m_actions->currentRecording());
    }

    void enterEnlargesAndDeleteRemovesTheCurrentTile() {
        QSignalSpy enlarge(m_actions, &TileActions::fullScreenRequested);
        m_actions->setCurrentTileId(m_tile);
        m_commands->trigger(QStringLiteral("tile.enlarge"));
        QCOMPARE(enlarge.size(), 1);
        QCOMPARE(enlarge.first().at(0).toMap().value("cameraId").toString(),
                 QStringLiteral("cam-front"));
        m_commands->trigger(QStringLiteral("tile.remove"));
        QCOMPARE(m_layout->rowCount(), 0);
        // The removed tile is no longer current, so the keys rest.
        QVERIFY(m_actions->currentTileId().isEmpty());
        QVERIFY(!m_commands->isEnabled(QStringLiteral("tile.remove")));
    }

    void onlyTheActiveMatrixAnswersTheTileKeys() {
        QSignalSpy enlarge(m_actions, &TileActions::fullScreenRequested);
        m_actions->setCurrentTileId(m_tile);
        m_actions->setActive(false);
        m_commands->trigger(QStringLiteral("tile.enlarge"));
        m_commands->trigger(QStringLiteral("tile.remove"));
        QCOMPARE(enlarge.size(), 0);
        QCOMPARE(m_layout->rowCount(), 1);
        m_actions->setActive(true);
        m_commands->trigger(QStringLiteral("tile.enlarge"));
        QCOMPARE(enlarge.size(), 1);
    }

    void replayPlaysOnlyThisCameraFromThirtySecondsAgo() {
        const QDateTime before = QDateTime::currentDateTimeUtc();
        m_actions->replay(m_tile);
        QVERIFY(!m_timeline->isLive());
        QVERIFY(m_timeline->isPlaying());
        QCOMPARE(m_timeline->scopeCameraId(), QStringLiteral("cam-front"));
        const QDateTime at = QDateTime::fromString(m_timeline->currentInstant(), Qt::ISODateWithMs);
        QVERIFY(qAbs(at.secsTo(before) - TileActions::kReplaySecs) <= 1);
    }

    void aSnapshotNeedsLiveVideo() {
        QSignalSpy toast(m_toasts, &ToastHub::toast);
        QTemporaryDir dir;
        m_actions->setSnapshotDir(dir.path());
        // No stream on screen in a unit test: nothing is saved.
        m_actions->snapshot(m_tile);
        QCOMPARE(toast.size(), 1);
        QCOMPARE(toast.first().at(0).toString(), QStringLiteral("No picture yet to save."));
        QVERIFY(QDir(dir.path()).isEmpty());
        m_timeline->seekTo(QStringLiteral("2026-12-26T10:00:00.000Z"));
        m_actions->snapshot(m_tile);
        QVERIFY(toast.last().at(0).toString().contains("Go live"));
    }

    void snapshotNamesAreSafeFileNames() {
        const QDateTime at(QDate(2026, 12, 26), QTime(14, 5, 30));
        QCOMPARE(TileActions::snapshotName(QStringLiteral("Front Door"), at),
                 QStringLiteral("Front Door 2026-12-26 14-05-30.jpg"));
        QCOMPARE(TileActions::snapshotName(QStringLiteral("Gate 1/2: east"), at),
                 QStringLiteral("Gate 1-2- east 2026-12-26 14-05-30.jpg"));
        QCOMPARE(TileActions::snapshotName(QStringLiteral("  "), at),
                 QStringLiteral("Camera 2026-12-26 14-05-30.jpg"));
    }
};

QTEST_GUILESS_MAIN(TestTileActions)
#include "tst_TileActions.moc"
