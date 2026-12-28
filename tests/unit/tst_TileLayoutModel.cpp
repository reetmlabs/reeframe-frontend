// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "TileLayoutModel.h"

#include <QCoreApplication>
#include <QRect>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QUuid>

class TestTileLayoutModel : public QObject {
    Q_OBJECT

    AppDatabase* m_db = nullptr;
    TileLayoutModel* m_model = nullptr;

    // A site of its own per test, so tests never see each other's profiles.
    void freshSite() { m_model->setActiveSiteId(QUuid::createUuid().toString()); }

    QString placeCamera(const QString& cameraId) {
        const QString tile = m_model->addTile();
        m_model->assignCamera(tile, cameraId);
        return tile;
    }

    QStringList camerasInOrder() const {
        QStringList out;
        for (int i = 0; i < m_model->rowCount(); ++i) {
            const QVariantMap t = m_model->tileById(m_model->tileIdAt(i));
            out << QStringLiteral("%1@%2,%3").arg(t["cameraId"].toString()).arg(t["col"].toInt())
                       .arg(t["row"].toInt());
        }
        out.sort();
        return out;
    }

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Tile Layout Tests"));
        m_db = new AppDatabase(this);
        m_model = new TileLayoutModel(m_db, this);
    }

    void init() { freshSite(); }

    void aNewSiteGetsACleanDefaultProfile() {
        QVERIFY(!m_model->activeProfileId().isEmpty());
        QCOMPARE(m_model->profileName(m_model->activeProfileId()), QStringLiteral("Default"));
        QCOMPARE(m_model->templateId(), QStringLiteral("custom"));
        QCOMPARE(m_model->columns(), 8);
        QCOMPARE(m_model->rows(), 0);
        QVERIFY(!m_model->dirty());
    }

    void templatesCoverTheirGrid() {
        for (const auto& t : TileLayoutModel::templates()) {
            int area = 0;
            for (const auto& c : t.cells) {
                QVERIFY2(c.col + c.colSpan <= t.columns && c.row + c.rowSpan <= t.rows,
                         qPrintable(t.id));
                area += c.colSpan * c.rowSpan;
            }
            QCOMPARE(area, t.columns * t.rows);
        }
        QCOMPARE(TileLayoutModel::templateFor("1+5").cells.size(), 6);
        QCOMPARE(TileLayoutModel::templateFor("1+7").cells.size(), 8);
        QCOMPARE(TileLayoutModel::templateFor("2+8").cells.size(), 10);
    }

    void aTemplateLaysCamerasOutInReadingOrder() {
        placeCamera("a");
        placeCamera("b");
        placeCamera("c");
        m_model->save();
        QSignalSpy dirty(m_model, &TileLayoutModel::dirtyChanged);
        QCOMPARE(m_model->applyTemplate("2x2"), 0);
        QCOMPARE(m_model->templateId(), QStringLiteral("2x2"));
        QCOMPARE(m_model->columns(), 2);
        QCOMPARE(m_model->rows(), 2);
        QCOMPARE(m_model->rowCount(), 4);
        QCOMPARE(camerasInOrder(), (QStringList{"@1,1", "a@0,0", "b@1,0", "c@0,1"}));
        QVERIFY(m_model->dirty());
        QCOMPARE(dirty.count(), 1);
        // Fewer cells than cameras: the rest leave the layout.
        QCOMPARE(m_model->applyTemplate("1"), 2);
        QCOMPARE(camerasInOrder(), (QStringList{"a@0,0"}));
    }

    void movingATemplatesTileMakesItCustom() {
        placeCamera("a");
        m_model->applyTemplate("2x2");
        // A 2 x 2 tile in the empty bottom row would overlap; resize instead.
        const QString first = m_model->tileIdAt(0);
        m_model->removeTile(m_model->tileIdAt(1));
        m_model->resizeTile(first, 2, 1);
        QCOMPARE(m_model->templateId(), QStringLiteral("custom"));
        QCOMPARE(m_model->columns(), 2);
        QCOMPARE(m_model->rows(), 0);
    }

    void droppingOnATileSwapsTheCameras() {
        placeCamera("a");
        placeCamera("b");
        m_model->applyTemplate("2x2");
        m_model->moveOrSwap(m_model->tileIdAt(0), 1, 0);
        QCOMPARE(camerasInOrder(), (QStringList{"@0,1", "@1,1", "a@1,0", "b@0,0"}));
        QCOMPARE(m_model->templateId(), QStringLiteral("2x2"));
        // Onto an empty tile: the camera moves there.
        m_model->moveOrSwap(m_model->tileIdAt(1), 1, 1);
        QCOMPARE(camerasInOrder(), (QStringList{"@0,1", "@1,0", "a@1,1", "b@0,0"}));
    }

    void saveAndRevert() {
        placeCamera("a");
        QVERIFY(m_model->dirty());
        m_model->save();
        QVERIFY(!m_model->dirty());
        m_model->applyTemplate("3x3");
        placeCamera("ignored");  // Custom grids only; still a change.
        QVERIFY(m_model->dirty());
        m_model->revert();
        QVERIFY(!m_model->dirty());
        QCOMPARE(m_model->templateId(), QStringLiteral("custom"));
        QCOMPARE(m_model->columns(), 8);
        QCOMPARE(camerasInOrder(), (QStringList{"a@0,0"}));
    }

    void changesSurviveAReloadAndStayUnsaved() {
        const QString profile = m_model->activeProfileId();
        placeCamera("a");
        m_model->setActiveProfileId(QString());
        QVERIFY(m_model->profileDirty(profile));
        m_model->setActiveProfileId(profile);
        QVERIFY(m_model->dirty());
        QCOMPARE(camerasInOrder(), (QStringList{"a@0,0"}));
    }

    void saveAsLeavesTheOriginalAsSaved() {
        const QString original = m_model->activeProfileId();
        placeCamera("a");
        m_model->save();
        placeCamera("b");
        const QString copy = m_model->saveAs("Night watch");
        QVERIFY(!copy.isEmpty());
        QCOMPARE(m_model->activeProfileId(), copy);
        QVERIFY(!m_model->dirty());
        QCOMPARE(m_model->rowCount(), 2);
        QVERIFY(!m_model->profileDirty(original));
        m_model->setActiveProfileId(original);
        QCOMPARE(camerasInOrder(), (QStringList{"a@0,0"}));
    }

    void duplicateCopiesTheLayout() {
        placeCamera("a");
        m_model->applyTemplate("2x2");
        const QString copy = m_model->duplicateProfile(m_model->activeProfileId(), "Copy");
        m_model->setActiveProfileId(copy);
        QCOMPARE(m_model->templateId(), QStringLiteral("2x2"));
        QCOMPARE(m_model->rowCount(), 4);
        QVERIFY(!m_model->dirty());
    }

    void sharingAndMakingPersonal() {
        const QString profile = m_model->activeProfileId();
        QSignalSpy profiles(m_model, &TileLayoutModel::profilesChanged);
        QVERIFY(!m_model->isSharedProfile(profile));
        m_model->assignProfileToSite(profile, "another-site");
        QVERIFY(m_model->isSharedProfile(profile));
        m_model->makePersonal(profile);
        QVERIFY(!m_model->isSharedProfile(profile));
        QCOMPARE(profiles.count(), 2);
    }

    // An extra matrix of the loaded profile, floating, with one camera.
    QString addExtraMatrix(const QString& cameraId) {
        const QString profile = m_model->activeProfileId();
        const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_db->insertTileProfile(id, QStringLiteral(""), m_model->activeSiteId());
        ProfileMatrixRecord m;
        m.matrixId = id;
        m.profileId = profile;
        m.position = 1;
        m.floating = true;
        m.geometry = QRect(100, 50, 800, 450);
        m.screen = QStringLiteral("HDMI-1");
        m_db->saveProfileMatrix(m);
        TileLayoutModel extra(m_db);
        extra.showMatrix(m_model->activeSiteId(), id);
        extra.assignCamera(extra.addTile(), cameraId);
        extra.save();
        return id;
    }

    void extraMatricesStayOutOfTheProfileList() {
        const QStringList before = m_model->profileIds();
        const QString extra = addExtraMatrix("cam-x");
        QCOMPARE(m_model->profileIds(), before);
        QCOMPARE(m_model->extraMatrixIds(m_model->activeProfileId()), QStringList{extra});
        const auto rows = m_db->loadProfileMatrices(m_model->activeProfileId());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().geometry, QRect(100, 50, 800, 450));
        QCOMPARE(rows.first().screen, QStringLiteral("HDMI-1"));
        QVERIFY(rows.first().floating);
    }

    void anExtraMatrixMakesItsProfileUnsaved() {
        const QString profile = m_model->activeProfileId();
        const QString id = addExtraMatrix("cam-x");
        QVERIFY(!m_model->profileDirty(profile));
        TileLayoutModel extra(m_db);
        extra.showMatrix(m_model->activeSiteId(), id);
        extra.assignCamera(extra.addTile(), "cam-y");
        QVERIFY(extra.dirty());
        QVERIFY(m_model->profileDirty(profile));
        extra.save();
        QVERIFY(!m_model->profileDirty(profile));
    }

    void saveAsCopiesTheExtraMatricesAndRevertsTheOriginal() {
        const QString original = m_model->activeProfileId();
        const QString id = addExtraMatrix("cam-x");
        {
            TileLayoutModel extra(m_db);
            extra.showMatrix(m_model->activeSiteId(), id);
            extra.assignCamera(extra.addTile(), "cam-y");
        }
        const QString copy = m_model->saveAs("Two screens");
        const QStringList copied = m_model->extraMatrixIds(copy);
        QCOMPARE(copied.size(), 1);
        TileLayoutModel check(m_db);
        check.showMatrix(m_model->activeSiteId(), copied.first());
        QCOMPARE(check.rowCount(), 2);
        QVERIFY(!check.dirty());
        check.showMatrix(m_model->activeSiteId(), id);
        QCOMPARE(check.rowCount(), 1);
        QVERIFY(!m_model->profileDirty(original));
        QCOMPARE(m_db->loadProfileMatrices(copy).first().screen, QStringLiteral("HDMI-1"));
    }

    void deletingAProfileTakesItsMatrices() {
        const QString profile = m_model->activeProfileId();
        const QString id = addExtraMatrix("cam-x");
        m_model->deleteProfile(profile);
        QVERIFY(m_db->loadProfileMatrices(profile).isEmpty());
        QVERIFY(m_db->loadTileProfile(id).id.isEmpty());
        QVERIFY(m_db->loadTileFormations(id).isEmpty());
    }

    void deletingAnExtraMatrixKeepsTheProfile() {
        const QString profile = m_model->activeProfileId();
        const QString id = addExtraMatrix("cam-x");
        m_db->deleteProfileMatrix(id);
        QVERIFY(m_model->extraMatrixIds(profile).isEmpty());
        QVERIFY(m_db->loadTileFormations(id).isEmpty());
        QCOMPARE(m_db->loadTileProfile(profile).id, profile);
    }
};

QTEST_GUILESS_MAIN(TestTileLayoutModel)
#include "tst_TileLayoutModel.moc"
