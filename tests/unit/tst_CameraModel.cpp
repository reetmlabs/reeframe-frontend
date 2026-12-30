// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "BackendClient.h"
#include "CameraFormViewModel.h"
#include "CameraModel.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "SiteManager.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

// CameraModel against the fake backend: the camera's fields as the server
// sends them, saving some of them, and the camera's own retention.
class TestCameraModel : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;
    CameraModel* m_model = nullptr;

    QVariant value(int row, int role) const { return m_model->index(row).data(role); }

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Camera Model Tests"));
        const QJsonObject camera{
            {"id", "cam-1"}, {"name", "Lobby"}, {"description", "Ground floor"},
            {"rtsp_url", "rtsp://10.0.0.5/main"}, {"enabled", true}, {"live", true},
            {"recording", false}, {"desired_recording", true}, {"manufacturer", "Acme"},
            {"model", "Dome 4"}, {"motion_detection_enabled", true},
            {"motion_detection_mode", "full"}, {"live_view_stream", "main"}};
        const QJsonObject scenario{
            {"user", QJsonObject{{"username", "u"}, {"password", "pw"}, {"role", "admin"}}},
            {"health", QJsonObject{{"version", "test"}}},
            {"collections", QJsonObject{{"/cameras", QJsonArray{camera}}}}};
        QFile f(m_dir.filePath("scenario.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(scenario).toJson());
        f.close();
        auto* server = new FakeBackendServer(f.fileName(), 0, this);
        m_db = new AppDatabase(this);
        m_coordinators = new CoordinatorManager(m_db, this);
        m_sites = new SiteManager(m_db, m_coordinators, this);
        m_model = new CameraModel(m_sites, this);
        const QString siteId = m_sites->addSite("Site");
        m_sites->addNode(siteId, server->url());
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(siteId));
        BackendClient* client = m_sites->clientForSite(siteId);
        QSignalSpy perms(client, &BackendClient::permissionsChanged);
        client->signIn("u", "pw");
        if (!client->permissionsKnown())
            perms.wait(5000);
        m_model->refresh();
        QTRY_COMPARE_WITH_TIMEOUT(m_model->rowCount(), 1, 5000);
    }

    void readsTheServersFields() {
        QCOMPARE(value(0, CameraModel::CameraLocationRole).toString(), QStringLiteral("Ground floor"));
        QCOMPARE(value(0, CameraModel::CameraLiveRole).toBool(), true);
        QCOMPARE(value(0, CameraModel::CameraDesiredRecordingRole).toBool(), true);
        QCOMPARE(value(0, CameraModel::CameraManufacturerRole).toString(), QStringLiteral("Acme"));
        QCOMPARE(value(0, CameraModel::CameraModelRole).toString(), QStringLiteral("Dome 4"));
        QCOMPARE(value(0, CameraModel::CameraMotionEnabledRole).toBool(), true);
        QCOMPARE(value(0, CameraModel::CameraMotionModeRole).toString(), QStringLiteral("full"));
        QCOMPARE(value(0, CameraModel::CameraLiveViewStreamRole).toString(), QStringLiteral("main"));
    }

    void patchChangesOnlyTheGivenFields() {
        QSignalSpy done(m_model, &CameraModel::patchSucceeded);
        m_model->patchCamera("cam-1", {{"name", "Front lobby"}, {"motion_detection_enabled", false}});
        QVERIFY(done.wait(5000));
        QCOMPARE(value(0, CameraModel::CameraNameRole).toString(), QStringLiteral("Front lobby"));
        QCOMPARE(value(0, CameraModel::CameraMotionEnabledRole).toBool(), false);
        QCOMPARE(value(0, CameraModel::CameraManufacturerRole).toString(), QStringLiteral("Acme"));
    }

    void retentionFollowsTheDefaultUntilSet() {
        QSignalSpy loaded(m_model, &CameraModel::retentionLoaded);
        m_model->fetchRetention("cam-1");
        QVERIFY(loaded.wait(5000));
        QCOMPARE(loaded.last().at(1).toInt(), -1);
        m_model->setRetention("cam-1", 14);
        QVERIFY(loaded.wait(5000));
        QCOMPARE(loaded.last().at(1).toInt(), 14);
        m_model->setRetention("cam-1", -1);
        QVERIFY(loaded.wait(5000));
        QCOMPARE(loaded.last().at(1).toInt(), -1);
    }

    void formChecksWhatItSaves() {
        CameraFormViewModel form;
        form.setModel(m_model);
        form.setCameraId("cam-1");
        QVERIFY(form.hasCamera());
        QVERIFY(!form.dirty());
        form.setRtspUrl("http://not-rtsp");
        QVERIFY(!form.rtspError().isEmpty());
        QVERIFY(!form.canSave());
        form.setRtspUrl("rtsp://10.0.0.5/main");
        QVERIFY(!form.dirty());
        form.setName(" ");
        QVERIFY(!form.nameError().isEmpty());
        form.revert();
        QVERIFY(!form.dirty());
    }

    void formSavesFieldsRecordingAndRetentionTogether() {
        CameraFormViewModel form;
        form.setModel(m_model);
        form.setCameraId("cam-1");
        QTRY_VERIFY(!form.saving());
        form.setLocation("Back office");
        form.setRecordingIndex(form.recordingIndex() == 0 ? 1 : 0);
        const bool recordingWanted = form.recordingIndex() == 0;
        form.setRetentionIndex(1);
        form.setRetentionDays(21);
        QVERIFY(form.canSave());
        QSignalSpy saved(&form, &CameraFormViewModel::saved);
        form.save();
        QVERIFY(form.saving());
        QVERIFY(saved.wait(5000));
        QVERIFY(!form.dirty());
        QVERIFY(form.errorText().isEmpty());
        QCOMPARE(value(0, CameraModel::CameraLocationRole).toString(), QStringLiteral("Back office"));
        QCOMPARE(value(0, CameraModel::CameraDesiredRecordingRole).toBool(), recordingWanted);
        QCOMPARE(form.retentionDays(), 21);
        // A new form reads the stored retention back.
        CameraFormViewModel again;
        again.setModel(m_model);
        again.setCameraId("cam-1");
        QTRY_COMPARE_WITH_TIMEOUT(again.retentionIndex(), 1, 5000);
        QCOMPARE(again.retentionDays(), 21);
    }
};

QTEST_MAIN(TestCameraModel)
#include "tst_CameraModel.moc"
