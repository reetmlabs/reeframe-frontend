// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QTemporaryDir>
#include <QObject>

class CommandRegistry;
class ShellViewModel;
class StatusInfoViewModel;
class AuditViewModel;
class CamerasViewModel;
class EventsViewModel;
class ExportJobs;
class SearchViewModel;
class SitesViewModel;
class ConnectionViewModel;
class AccountSitesViewModel;
class SiteFacts;
class SiteBadgeEditViewModel;
class LayoutSitesViewModel;
class MultiSiteViewModel;
class SiteCameraDirectory;
class TimelineController;
class TimelineViewModel;
class QQmlEngine;
class AppDatabase;
class SiteManager;
class CoordinatorManager;
class CameraModel;
class MatrixProfileModel;
class TileLayoutModel;
class OverlayPrefs;
class AppPrefs;
class PreferencesModel;
class UsersViewModel;
class HealthViewModel;
class FirstRunViewModel;
class AlertsViewModel;
class SourceModel;
class DestinationModel;
class PipelineModel;
class PipelineGraphModel;
class RunModel;
class RecordingModel;
class EventModel;
class ExportModel;
class ThumbnailCache;
class VideoSinkRegistry;
class FakeBackendServer;
class TestFactory;
class TestFiles;

// Registers the same C++ context properties as src/main.cpp so QML test
// files can drive the real "Reeframe" module views (App.qml, MatrixView.qml,
// ...) exactly as they run in production, without duplicating the wiring.
class TestSetup : public QObject {
    Q_OBJECT
  public:
    TestSetup();

  public slots:
    void qmlEngineAvailable(QQmlEngine* engine);

  private:
    // Each run starts with empty app data, so rows left by earlier runs
    // (such as layouts that span sites, listed on every site) can't
    // change what a test sees.
    QTemporaryDir m_dataDir;
    AppDatabase* m_db = nullptr;
    ThumbnailCache* m_thumbnailCache = nullptr;
    SiteManager* m_siteManager = nullptr;
    CoordinatorManager* m_coordinatorManager = nullptr;
    CameraModel* m_cameraModel = nullptr;
    MatrixProfileModel* m_matrixProfileModel = nullptr;
    TileLayoutModel* m_tileLayoutModel = nullptr;
    OverlayPrefs* m_overlayPrefs = nullptr;
    SourceModel* m_sourceModel = nullptr;
    DestinationModel* m_destinationModel = nullptr;
    PipelineModel* m_pipelineModel = nullptr;
    PipelineGraphModel* m_pipelineGraphModel = nullptr;
    RunModel* m_runModel = nullptr;
    RecordingModel* m_recordingModel = nullptr;
    EventModel* m_eventModel = nullptr;
    ExportModel* m_exportModel = nullptr;
    VideoSinkRegistry* m_videoSinkRegistry = nullptr;
    FakeBackendServer* m_emptyBackend = nullptr;
    FakeBackendServer* m_rejectingBackend = nullptr;
    FakeBackendServer* m_scenarioBackend = nullptr;
    TestFactory* m_testFactory = nullptr;
    TestFiles* m_testFiles = nullptr;
    CommandRegistry* m_commands = nullptr;
    ShellViewModel* m_shell = nullptr;
    StatusInfoViewModel* m_statusInfo = nullptr;
    AuditViewModel* m_audit = nullptr;
    CamerasViewModel* m_cameras = nullptr;
    EventsViewModel* m_eventsView = nullptr;
    ExportJobs* m_jobs = nullptr;
    SearchViewModel* m_search = nullptr;
    AppPrefs* m_appPrefs = nullptr;
    PreferencesModel* m_preferences = nullptr;
    UsersViewModel* m_users = nullptr;
    HealthViewModel* m_health = nullptr;
    FirstRunViewModel* m_firstRun = nullptr;
    AlertsViewModel* m_alerts = nullptr;
    class ToastHub* m_toasts = nullptr;
    class LiveLayoutViewModel* m_liveLayout = nullptr;
    SitesViewModel* m_sitesView = nullptr;
    ConnectionViewModel* m_connection = nullptr;
    MultiSiteViewModel* m_multiSite = nullptr;
    LayoutSitesViewModel* m_layoutSites = nullptr;
    AccountSitesViewModel* m_accountSites = nullptr;
    SiteFacts* m_siteFacts = nullptr;
    SiteBadgeEditViewModel* m_siteBadgeEdit = nullptr;
    SiteCameraDirectory* m_siteCameras = nullptr;
    TimelineController* m_timeline = nullptr;
    TimelineViewModel* m_timelineBar = nullptr;
};
