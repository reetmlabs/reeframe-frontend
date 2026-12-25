// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "TileLayoutModel.h"

#include <QHash>
#include <QStandardPaths>
#include <QTest>

// A layout's tiles each carry their camera's site, so one layout can mix
// sites. Per-site layouts are listed on their site; mixed ones on every
// site, as "Name (Site)".
class TestMixedLayouts : public QObject {
    Q_OBJECT

    AppDatabase* m_db = nullptr;
    TileLayoutModel* m_layout = nullptr;
    const QHash<QString, QString> m_names{{"site-a", "Head office"}, {"site-b", "Depot East"}};

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Mixed Layout Tests"));
        m_db = new AppDatabase(this);
    }

    void init() {
        m_layout = new TileLayoutModel(m_db, this);
        m_layout->setSiteNameResolver([this](const QString& id) { return m_names.value(id); });
        m_layout->setActiveSiteId(QStringLiteral("site-a"));
    }

    void cleanup() {
        for (const QString& site : {QStringLiteral("site-a"), QStringLiteral("site-b")}) {
            m_layout->setActiveSiteId(site);
            for (const QString& id : m_layout->profileIds())
                m_layout->deleteProfile(id);
        }
        delete m_layout;
    }

    void aTileKeepsTheSiteOfItsCamera() {
        const QString a = m_layout->addTile();
        const QString b = m_layout->addTile();
        m_layout->assignCamera(a, "cam-front");
        m_layout->assignCamera(b, "cam-front", "site-b");
        QCOMPARE(m_layout->tileById(a).value("siteId").toString(), QStringLiteral("site-a"));
        QCOMPARE(m_layout->tileById(b).value("siteId").toString(), QStringLiteral("site-b"));
        // The same camera id on two sites is two cameras.
        QVERIFY(m_layout->hasCameraAssigned("cam-front"));
        QVERIFY(m_layout->hasCameraAssigned("cam-front", "site-b"));
        QVERIFY(!m_layout->hasCameraAssigned("cam-yard", "site-b"));
        QCOMPARE(m_layout->siteIds(), (QStringList{"site-a", "site-b"}));
        QCOMPARE(m_layout->assignedCameraIds(), QStringList{"cam-front"});

        // Read back from the database.
        const QString profile = m_layout->activeProfileId();
        m_layout->setActiveProfileId({});
        m_layout->setActiveProfileId(profile);
        QCOMPARE(m_layout->siteIds(), (QStringList{"site-a", "site-b"}));
        QCOMPARE(m_layout->index(1).data(TileLayoutModel::TileSiteIdRole).toString(),
                 QStringLiteral("site-b"));
    }

    void aMixedLayoutIsListedOnEverySiteAsNameAndSite() {
        const QString wall = m_layout->createProfile("Control room");
        const QString own = m_layout->createProfile("Shop floor");
        m_layout->setActiveProfileId(wall);
        m_layout->assignCamera(m_layout->addTile(), "cam-front");
        QVERIFY(!m_layout->isMixedProfile(wall));
        QCOMPARE(m_layout->profileLabel(wall), QStringLiteral("Control room"));

        m_layout->assignCamera(m_layout->addTile(), "cam-yard", "site-b");
        QVERIFY(m_layout->isMixedProfile(wall));
        QCOMPARE(m_layout->profileLabel(wall), QStringLiteral("Control room (Head office)"));

        m_layout->setActiveSiteId("site-b");
        const QStringList onB = m_layout->profileIds();
        QVERIFY(onB.contains(wall));
        QVERIFY(!onB.contains(own));
    }

    void aSiteOpensItsOwnLayoutNotOnlyAMixedOne() {
        m_layout->assignCamera(m_layout->addTile(), "cam-front");
        m_layout->assignCamera(m_layout->addTile(), "cam-yard", "site-b");
        const QString mixed = m_layout->activeProfileId();
        m_layout->setActiveProfileId({});
        m_layout->setActiveSiteId("site-b");
        // site-b has no layout of its own yet: it gets one.
        QVERIFY(m_layout->activeProfileId() != mixed);
        QCOMPARE(m_layout->profileName(m_layout->activeProfileId()), QStringLiteral("Default"));
        QVERIFY(m_layout->profileIds().contains(mixed));
    }

    void reassigningATileReplacesItsCameraAndSite() {
        const QString tile = m_layout->addTile();
        m_layout->assignCamera(tile, "cam-front");
        m_layout->assignCamera(tile, "cam-yard", "site-b");
        QCOMPARE(m_layout->siteIds(), QStringList{"site-b"});
        const QString profile = m_layout->activeProfileId();
        m_layout->setActiveProfileId({});
        m_layout->setActiveProfileId(profile);
        QCOMPARE(m_layout->rowCount(), 1);
        QCOMPARE(m_layout->tileById(tile).value("cameraId").toString(), QStringLiteral("cam-yard"));
    }

    void deletingACameraRemovesOnlyThatSitesTiles() {
        const QString a = m_layout->addTile();
        const QString b = m_layout->addTile();
        m_layout->assignCamera(a, "cam-front");
        m_layout->assignCamera(b, "cam-front", "site-b");
        m_layout->removeTilesForCamera("cam-front");
        QCOMPARE(m_layout->rowCount(), 1);
        QCOMPARE(m_layout->tileById(b).value("siteId").toString(), QStringLiteral("site-b"));
    }
};

QTEST_MAIN(TestMixedLayouts)
#include "tst_MixedLayouts.moc"
