// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "CameraModel.h"
#include "CoordinatorManager.h"
#include "MatrixViewModel.h"
#include "MultiSiteViewModel.h"
#include "SiteCameraDirectory.h"
#include "SiteManager.h"
#include "TileLayoutModel.h"

#include <QAbstractItemModelTester>
#include <QCoreApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

namespace {

// Records stream requests instead of sending them to a backend.
class RecordingMatrixViewModel : public MatrixViewModel {
  public:
    QStringList requests;

  protected:
    void requestStream(const QString& cameraId, bool start) override {
        requests.append((start ? QStringLiteral("start ") : QStringLiteral("stop ")) + cameraId);
    }
    void requestSiteStream(const QString& siteId, const QString& cameraId, bool start) override {
        requests.append((start ? QStringLiteral("start ") : QStringLiteral("stop ")) + siteId +
                        '/' + cameraId);
    }
};

} // namespace

class TestMatrixViewModel : public QObject {
    Q_OBJECT

  private slots:
    void cellsKeepVideosShapeUnlessRowsMustFit() {
        // 8 columns of 160 px: a 90 px row makes a 2 x 2 tile 16:9.
        QCOMPARE(MatrixViewModel::rowHeight(1280, 720, 1), 90.0);
        // Ten rows can't be 90 px high in 720 px.
        QCOMPARE(MatrixViewModel::rowHeight(1280, 720, 9), 72.0);
        // An empty grid still has cells.
        QCOMPARE(MatrixViewModel::rowHeight(1280, 720, -1), 90.0);
    }

    void templateCellsStaySixteenByNine() {
        // 3 x 3 in 1280 x 600: rows fit the height and the columns narrow.
        const qreal row = MatrixViewModel::rowHeight(1280, 600, 0, 3, 3);
        QCOMPARE(row, 200.0);
        QCOMPARE(MatrixViewModel::columnWidth(1280, row, 3, 3), 200.0 * 16 / 9);
        // A wide enough height: the width decides and the cells fill it.
        const qreal wide = MatrixViewModel::rowHeight(1280, 1000, 0, 2, 2);
        QCOMPARE(wide, 360.0);
        QCOMPARE(MatrixViewModel::columnWidth(1280, wide, 2, 2), 640.0);
        // A custom grid always fills the width.
        QCOMPARE(MatrixViewModel::columnWidth(1280, 72, 8, 0), 160.0);
    }

    void initTestCase() {
        m_db = new AppDatabase(this);
        m_coordinators = new CoordinatorManager(m_db, this);
        m_sites = new SiteManager(m_db, m_coordinators, this);
    }

    void init() {
        m_cameras = new CameraModel(m_sites, this);
        m_cameras->insertTestCamera(QStringLiteral("cam-front"), QStringLiteral("Front Door"), true);
        m_cameras->insertTestCamera(QStringLiteral("cam-yard"), QStringLiteral("Back Yard"));
        m_layout = new TileLayoutModel(m_db, this);
        // A fresh site gets a fresh, empty default profile.
        m_layout->setActiveSiteId(QStringLiteral("unit-site-%1").arg(++m_siteCounter));
        m_vm = new RecordingMatrixViewModel;
        m_tester = new QAbstractItemModelTester(m_vm);
        m_vm->setCameras(m_cameras);
        m_vm->setTileLayout(m_layout);
    }

    void cleanup() {
        delete m_tester;
        delete m_vm;
        delete m_layout;
        delete m_cameras;
    }

    void aTileShowsItsCamerasData() {
        const QString tileId = m_layout->addTile();
        m_layout->assignCamera(tileId, QStringLiteral("cam-front"));
        const QModelIndex tile = tileIndex(tileId);
        QCOMPARE(tile.data(MatrixViewModel::HasCameraRole).toBool(), true);
        QCOMPARE(tile.data(MatrixViewModel::CameraNameRole).toString(), QStringLiteral("Front Door"));
        QCOMPARE(tile.data(MatrixViewModel::CameraRecordingRole).toBool(), true);
        QCOMPARE(m_vm->roleNames().value(MatrixViewModel::CameraNameRole), "tileCameraName");
    }

    void assigningACameraUpdatesTheTilesData() {
        const QString tileId = m_layout->addTile();
        QSignalSpy spy(m_vm, &QAbstractItemModel::dataChanged);
        m_layout->assignCamera(tileId, QStringLiteral("cam-yard"));
        bool sawName = false;
        for (const auto& args : spy)
            sawName |= args.at(2).value<QList<int>>().contains(MatrixViewModel::CameraNameRole);
        QVERIFY(sawName);
        QCOMPARE(tileIndex(tileId).data(MatrixViewModel::CameraNameRole).toString(),
                 QStringLiteral("Back Yard"));
    }

    void tilesLoadedWithACameraAskForTheirStream() {
        const QString tileId = m_layout->addTile();
        m_layout->assignCamera(tileId, QStringLiteral("cam-front"));
        RecordingMatrixViewModel fresh;
        fresh.setCameras(m_cameras);
        fresh.setTileLayout(m_layout);
        QVERIFY(fresh.requests.contains(QStringLiteral("start cam-front")));
    }

    void aCameraAssignedToAnEmptyTileAsksForItsStream() {
        // The first run builds its layout this way: a template, then cameras.
        m_layout->applyTemplate(QStringLiteral("2x2"));
        m_vm->requests.clear();
        m_layout->assignCamera(m_layout->tileIdAt(0), QStringLiteral("cam-front"));
        m_layout->assignCamera(m_layout->tileIdAt(1), QStringLiteral("cam-yard"));
        QCOMPARE(m_vm->requests, (QStringList{QStringLiteral("start cam-front"),
                                              QStringLiteral("start cam-yard")}));
    }

    void aCameraWithAStreamIsNotAskedAgain() {
        m_cameras->setRestreamUrlForTest(QStringLiteral("cam-front"),
                                         QStringLiteral("rtsp://h/front/sub"), true);
        const QString tileId = m_layout->addTile();
        m_vm->requests.clear();
        m_layout->assignCamera(tileId, QStringLiteral("cam-front"));
        QVERIFY(m_vm->requests.isEmpty());
    }

    void droppingOnTheGridPlacesTheCameraInThatCell() {
        m_vm->dropOnGrid(QStringLiteral("cam-yard"), 800 * 3 / 8.0, 170 * 1.2, 100, 170);
        QCOMPARE(m_vm->rowCount(), 1);
        const QModelIndex tile = m_vm->index(0, 0);
        QCOMPARE(tile.data(TileLayoutModel::TileColRole).toInt(), 3);
        QCOMPARE(tile.data(TileLayoutModel::TileRowRole).toInt(), 1);
        QCOMPARE(tile.data(TileLayoutModel::TileCameraIdRole).toString(), QStringLiteral("cam-yard"));
        QCOMPARE(m_vm->requests, QStringList{QStringLiteral("start cam-yard")});

        m_vm->dropOnGrid(QStringLiteral("cam-yard"), 0, 0, 100, 170);
        QCOMPARE(m_vm->rowCount(), 1);
    }

    void droppingOnATileReplacesItsCamera() {
        const QString tileId = m_layout->addTile();
        m_layout->assignCamera(tileId, QStringLiteral("cam-front"));
        m_vm->requests.clear();
        m_vm->dropOnTile(tileId, QStringLiteral("cam-yard"));
        QCOMPARE(m_vm->requests,
                 (QStringList{QStringLiteral("stop cam-front"), QStringLiteral("start cam-yard")}));
        QCOMPARE(tileIndex(tileId).data(TileLayoutModel::TileCameraIdRole).toString(),
                 QStringLiteral("cam-yard"));
    }

    void aFailedRequestIsRetriedWithBackoff() {
        const QString tileId = m_layout->addTile();
        m_layout->assignCamera(tileId, QStringLiteral("cam-front"));

        const QList<int> expected = {2000, 4000, 8000, 10000, 10000};
        for (int delay : expected) {
            emit m_cameras->restreamStartFailed(QStringLiteral("cam-front"), true);
            QCOMPARE(retryTimer()->interval(), delay);
        }
        QCOMPARE(tileIndex(tileId).data(MatrixViewModel::AwaitingRestreamRole).toBool(), true);

        m_vm->requests.clear();
        retryTimer()->start(1);
        QTRY_COMPARE(m_vm->requests, QStringList{QStringLiteral("start cam-front")});
        QCOMPARE(tileIndex(tileId).data(MatrixViewModel::AwaitingRestreamRole).toBool(), false);
    }

    void aStreamCancelsTheRetryAndResetsTheBackoff() {
        const QString tileId = m_layout->addTile();
        m_layout->assignCamera(tileId, QStringLiteral("cam-front"));
        emit m_cameras->restreamStartFailed(QStringLiteral("cam-front"), true);
        emit m_cameras->restreamStartFailed(QStringLiteral("cam-front"), true);

        m_cameras->setRestreamUrlForTest(QStringLiteral("cam-front"), QStringLiteral("rtsp://r/1"),
                                         true);
        QVERIFY(!retryTimer()->isActive());
        QCOMPARE(tileIndex(tileId).data(MatrixViewModel::RestreamUrlRole).toString(),
                 QStringLiteral("rtsp://r/1"));

        emit m_cameras->restreamStartFailed(QStringLiteral("cam-front"), true);
        QCOMPARE(retryTimer()->interval(), 2000);
    }

    void failuresOfOtherCamerasOrMainStreamsAreIgnored() {
        const QString tileId = m_layout->addTile();
        m_layout->assignCamera(tileId, QStringLiteral("cam-front"));
        emit m_cameras->restreamStartFailed(QStringLiteral("cam-yard"), true);
        emit m_cameras->restreamStartFailed(QStringLiteral("cam-front"), false);
        QCOMPARE(m_vm->findChildren<QTimer*>().size(), 0);
    }

    void theSameUrlAgainStillReopensTheTile() {
        const QString tileId = m_layout->addTile();
        m_layout->assignCamera(tileId, QStringLiteral("cam-front"));
        m_cameras->setRestreamUrlForTest(QStringLiteral("cam-front"), QStringLiteral("rtsp://r/1"),
                                         true);
        QStringList seen;
        connect(m_vm, &QAbstractItemModel::dataChanged, this,
                [&](const QModelIndex& index, const QModelIndex&, const QList<int>& roles) {
                    if (roles.contains(MatrixViewModel::RestreamUrlRole))
                        seen.append(index.data(MatrixViewModel::RestreamUrlRole).toString());
                });
        m_cameras->setRestreamUrlForTest(QStringLiteral("cam-front"), QStringLiteral("rtsp://r/1"),
                                         true);
        QCOMPARE(seen, (QStringList{QString(), QStringLiteral("rtsp://r/1")}));
    }

    void aRecoveredBackendGetsAskedForEveryTile() {
        m_layout->assignCamera(m_layout->addTile(), QStringLiteral("cam-front"));
        m_layout->assignCamera(m_layout->addTile(), QStringLiteral("cam-yard"));
        m_vm->requests.clear();
        emit m_cameras->backendRecovered();
        QCOMPARE(m_vm->requests,
                 (QStringList{QStringLiteral("start cam-front"), QStringLiteral("start cam-yard")}));
    }

    void closingATileStopsItsStream() {
        const QString tileId = m_layout->addTile();
        m_layout->assignCamera(tileId, QStringLiteral("cam-yard"));
        m_vm->requests.clear();
        m_vm->closeTile(tileId);
        QCOMPARE(m_vm->requests, QStringList{QStringLiteral("stop cam-yard")});
        QCOMPARE(m_vm->rowCount(), 0);
    }

    void fullScreenParamsDescribeTheCamera() {
        const QString tileId = m_layout->addTile();
        m_layout->assignCamera(tileId, QStringLiteral("cam-front"));
        m_cameras->setRestreamUrlForTest(QStringLiteral("cam-front"), QStringLiteral("rtsp://r/s"),
                                         true);
        const QVariantMap params = m_vm->fullScreenParams(tileId);
        QCOMPARE(params.value("cameraId").toString(), QStringLiteral("cam-front"));
        QCOMPARE(params.value("cameraName").toString(), QStringLiteral("Front Door"));
        QCOMPARE(params.value("subRestreamUrl").toString(), QStringLiteral("rtsp://r/s"));
        QCOMPARE(params.value("isRecording").toBool(), true);
    }

    void aTileOfAnotherSiteStreamsThroughThatSite() {
        SiteCameraDirectory directory(m_sites);
        directory.insertTestCamera("other-site", "Depot East", "cam-front", "Depot Front Door");
        m_vm->setSiteCameras(&directory);
        m_vm->requests.clear();
        m_vm->dropOnGrid("cam-front", 0, 0, 100, 100);
        m_vm->dropOnGrid("cam-front", 400, 0, 100, 100, "other-site");
        // The same camera id on two sites is two tiles, two streams.
        QCOMPARE(m_vm->requests,
                 (QStringList{"start cam-front", "start other-site/cam-front"}));
        QCOMPARE(m_vm->rowCount(), 2);
        const QModelIndex remote = m_vm->index(1, 0);
        QCOMPARE(remote.data(MatrixViewModel::OtherSiteRole).toBool(), true);
        QCOMPARE(remote.data(MatrixViewModel::CameraNameRole).toString(),
                 QStringLiteral("Depot Front Door"));
        QCOMPARE(remote.data(MatrixViewModel::SiteNameRole).toString(), QStringLiteral("Depot East"));
        QCOMPARE(m_vm->index(0, 0).data(MatrixViewModel::OtherSiteRole).toBool(), false);

        directory.setRestreamUrlForTest("other-site", "cam-front", "rtsp://depot/sub");
        QCOMPARE(remote.data(MatrixViewModel::RestreamUrlRole).toString(),
                 QStringLiteral("rtsp://depot/sub"));
        m_vm->closeTile(remote.data(TileLayoutModel::TileIdRole).toString());
        QCOMPARE(m_vm->requests.last(), QStringLiteral("stop other-site/cam-front"));
        m_vm->setSiteCameras(nullptr);
    }

    // Settings > Live > Site badge on tiles: Auto shows it only while the
    // layout mixes sites, Always on every tile with a camera, Never on none.
    void theSiteBadgeFollowsTheSetting() {
        SiteCameraDirectory directory(m_sites);
        directory.insertTestCamera("other-site", "Depot East", "cam-front", "Depot Front Door");
        m_vm->setSiteCameras(&directory);
        m_vm->dropOnGrid("cam-front", 0, 0, 100, 100);
        const auto shown = [this](int row) {
            return m_vm->index(row, 0).data(MatrixViewModel::ShowSiteBadgeRole).toBool();
        };
        QCOMPARE(m_vm->siteBadgeMode(), QStringLiteral("auto"));
        QCOMPARE(shown(0), false);
        m_vm->setSiteBadgeMode("always");
        QCOMPARE(shown(0), true);
        m_vm->setSiteBadgeMode("auto");
        m_vm->dropOnGrid("cam-front", 400, 0, 100, 100, "other-site");
        QCOMPARE(shown(0), true);
        QCOMPARE(shown(1), true);
        const auto spoken = [this](int row) {
            return m_vm->index(row, 0).data(MatrixViewModel::AccessibleNameRole).toString();
        };
        // With the badge shown a tile is read with its site's name, not its code.
        QCOMPARE(spoken(1), QStringLiteral("Depot Front Door, Depot East"));
        m_vm->setSiteBadgeMode("never");
        QCOMPARE(shown(0), false);
        QCOMPARE(shown(1), false);
        QCOMPARE(spoken(1), QStringLiteral("Depot Front Door"));
        m_vm->setSiteBadgeMode("auto");
        m_vm->setSiteCameras(nullptr);
    }

    void aThirdSiteIsRefusedInlineInDirectMode() {
        MultiSiteViewModel multiSite(m_sites, m_coordinators);
        multiSite.followLayout(m_layout);
        m_vm->setMultiSite(&multiSite);
        m_vm->dropOnGrid("cam-front", 0, 0, 100, 100);
        m_vm->dropOnGrid("cam-a", 200, 0, 100, 100, "site-two");
        QCOMPARE(m_vm->rowCount(), 2);
        // Two sites that don't report Pro run under the testing label.
        QVERIFY(multiSite.gridLabelVisible());
        QVERIFY(multiSite.noticeText().isEmpty());

        m_vm->dropOnGrid("cam-b", 400, 0, 100, 100, "site-three");
        QCOMPARE(m_vm->rowCount(), 2);
        QVERIFY(multiSite.noticeText().contains("Reeframe Pro"));
        // Replacing a camera with one of a site already shown is fine.
        m_vm->dropOnTile(m_vm->index(1, 0).data(TileLayoutModel::TileIdRole).toString(), "cam-c",
                         "site-two");
        QCOMPARE(m_vm->index(1, 0).data(TileLayoutModel::TileCameraIdRole).toString(),
                 QStringLiteral("cam-c"));
        QVERIFY(multiSite.noticeText().isEmpty());
        // Replacing the only tile of a site with a third site keeps two.
        m_vm->dropOnTile(m_vm->index(1, 0).data(TileLayoutModel::TileIdRole).toString(), "cam-b",
                         "site-three");
        QCOMPARE(m_layout->siteIds().size(), 2);
        m_vm->setMultiSite(nullptr);
    }

  private:
    QModelIndex tileIndex(const QString& tileId) const {
        for (int row = 0; row < m_vm->rowCount(); ++row) {
            const QModelIndex idx = m_vm->index(row, 0);
            if (idx.data(TileLayoutModel::TileIdRole).toString() == tileId)
                return idx;
        }
        return {};
    }

    QTimer* retryTimer() const {
        const auto timers = m_vm->findChildren<QTimer*>();
        return timers.size() == 1 ? timers.first() : nullptr;
    }

    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;
    CameraModel* m_cameras = nullptr;
    TileLayoutModel* m_layout = nullptr;
    RecordingMatrixViewModel* m_vm = nullptr;
    QAbstractItemModelTester* m_tester = nullptr;
    int m_siteCounter = 0;
};

int main(int argc, char** argv) {
    // The app database goes to a directory that is removed afterwards.
    QTemporaryDir data;
    qputenv("XDG_DATA_HOME", data.path().toUtf8());
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Unit Tests"));
    TestMatrixViewModel test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_MatrixViewModel.moc"
