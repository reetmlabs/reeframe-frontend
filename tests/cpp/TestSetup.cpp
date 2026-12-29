// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "TestSetup.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlEngine>

#include "AppDatabase.h"
#include "CameraModel.h"
#include "CommandCatalog.h"
#include "CommandRegistry.h"
#include "KeyRouter.h"
#include "CoordinatorManager.h"
#include "DestinationModel.h"
#include "FakeBackendServer.h"
#include "IconProvider.h"
#include "MatrixProfileModel.h"
#include "OverlayPrefs.h"
#include "AppPrefs.h"
#include "PreferencesModel.h"
#include "UsersViewModel.h"
#include "HealthViewModel.h"
#include "FirstRunViewModel.h"
#include "AlertsViewModel.h"
#include "PipelineGraphModel.h"
#include "PipelineModel.h"
#include "RecordingModel.h"
#include "EventModel.h"
#include "RunModel.h"
#include "ShellViewModel.h"
#include "ThemeManager.h"
#include "SiteManager.h"
#include "StatusInfoViewModel.h"
#include "AuditViewModel.h"
#include "CamerasViewModel.h"
#include "EventsViewModel.h"
#include "ExportJobs.h"
#include "SearchViewModel.h"
#include "LiveLayoutViewModel.h"
#include "MatrixWindows.h"
#include "ToastHub.h"
#include "TimelineController.h"
#include "TimelineViewModel.h"
#include "SitesViewModel.h"
#include "ConnectionViewModel.h"
#include "AccountSitesViewModel.h"
#include "SiteBadgeEditViewModel.h"
#include "SiteFacts.h"
#include "LayoutSitesViewModel.h"
#include "MultiSiteViewModel.h"
#include "SiteCameraDirectory.h"
#include "SourceModel.h"
#include "TestFactory.h"
#include "TestFiles.h"
#include "ThumbnailCache.h"
#include "TileLayoutModel.h"
#include "VideoSinkRegistry.h"

// QUICK_TEST_MAIN_WITH_SETUP constructs TestSetup *before* the
// QCoreApplication/QGuiApplication instance exists, so nothing here may touch
// QStandardPaths, QSqlDatabase, or anything else that requires qApp. All of
// that is deferred to qmlEngineAvailable(), which runs once the app and
// QQmlEngine both exist.
TestSetup::TestSetup() = default;

void TestSetup::qmlEngineAvailable(QQmlEngine* engine) {
    if (!m_db) {
        // Distinct app/org name so AppDatabase (QStandardPaths::AppLocalDataLocation)
        // resolves to its own SQLite file instead of the real app.db.
        QCoreApplication::setOrganizationName("Reeframe");
        QCoreApplication::setApplicationName("Reeframe VMS Tests");
        if (m_dataDir.isValid())
            qputenv("XDG_DATA_HOME", m_dataDir.path().toUtf8());

        // The app's own font, so text measures the same as in the app.
        ThemeManager::loadFonts();
        QGuiApplication::setFont(ThemeManager::instance()->appFont());

        m_db = new AppDatabase(this);
        m_coordinatorManager = new CoordinatorManager(m_db, this);
        m_siteManager = new SiteManager(m_db, m_coordinatorManager, this);
        m_siteFacts = new SiteFacts(m_db, m_siteManager, this);
        m_siteBadgeEdit = new SiteBadgeEditViewModel(m_siteFacts, m_siteManager, this);
        m_thumbnailCache = new ThumbnailCache(m_siteManager, this);
        m_cameraModel = new CameraModel(m_siteManager, this);
        m_siteCameras = new SiteCameraDirectory(m_siteManager, this);
        m_cameraModel->setSiteCameras(m_siteCameras);
        m_cameraModel->setSiteFacts(m_siteFacts);
        m_matrixProfileModel = new MatrixProfileModel(m_db, this);
        m_tileLayoutModel = new TileLayoutModel(m_db, this);
        m_tileLayoutModel->setSiteNameResolver(
            [this](const QString& id) { return m_siteManager->siteName(id); });
        m_overlayPrefs = new OverlayPrefs(m_db, this);
        m_sourceModel = new SourceModel(m_siteManager, this);
        m_destinationModel = new DestinationModel(m_siteManager, this);
        m_pipelineModel = new PipelineModel(m_siteManager, this);
        m_pipelineGraphModel = new PipelineGraphModel(m_siteManager, this);
        m_runModel = new RunModel(m_siteManager, this);
        QObject::connect(m_pipelineModel, &PipelineModel::triggered, m_runModel,
                         &RunModel::pipelineTriggered);
        m_recordingModel = new RecordingModel(m_siteManager, this);
        m_eventModel = new EventModel(m_siteManager, this);
        m_videoSinkRegistry = new VideoSinkRegistry(this);
        m_emptyBackend = new FakeBackendServer(true, this);
        m_rejectingBackend = new FakeBackendServer(false, this);
        // The end-to-end scenario: a stateful backend with a signed-in user,
        // its permissions and an activity log.
        m_scenarioBackend = new FakeBackendServer(
            QString::fromUtf8(REEFRAME_SCENARIO_PATH), 0, this);
        m_testFactory = new TestFactory(m_db, m_coordinatorManager, this);
        m_testFiles = new TestFiles(this);
        m_commands = new CommandRegistry(this);
        addDefaultCommands(m_commands);
        QCoreApplication::instance()->installEventFilter(new KeyRouter(m_commands, this));
        m_shell = new ShellViewModel(m_db, m_commands, this);
        QmlInstance<ShellViewModel>::set(m_shell);
        m_timeline = new TimelineController(this);
        m_timelineBar = new TimelineViewModel(m_timeline, m_siteManager, m_cameraModel, m_commands, this);
        m_timelineBar->setLayout(m_tileLayoutModel);
        m_audit = new AuditViewModel(m_siteManager, this);
        m_toasts = new ToastHub(this);
        QObject::connect(m_audit, &AuditViewModel::toast, m_toasts, &ToastHub::show);
        m_cameras = new CamerasViewModel(m_cameraModel, m_siteManager, m_commands, this);
        QObject::connect(m_cameras, &CamerasViewModel::toast, m_toasts, &ToastHub::show);
        m_jobs = new ExportJobs(m_siteManager, m_db, this);
        m_jobs->setFolder(m_dataDir.filePath(QStringLiteral("exports")));
        m_eventsView = new EventsViewModel(m_siteManager, m_cameraModel, m_shell, m_jobs, this);
        QObject::connect(m_eventsView, &EventsViewModel::toast, m_toasts, &ToastHub::show);
        m_search = new SearchViewModel(m_siteManager, m_cameraModel, m_shell, m_commands, m_jobs, this);
        m_appPrefs = new AppPrefs(m_db, ThemeManager::instance(), this);
        m_preferences = new PreferencesModel(m_appPrefs, m_overlayPrefs, m_siteManager, m_commands, this);
        m_alerts = new AlertsViewModel(m_siteManager, m_cameraModel, m_appPrefs, m_toasts, m_commands, this);
        m_alerts->setEvents(m_eventsView, m_shell);
        QObject::connect(m_preferences, &PreferencesModel::toast, m_toasts, &ToastHub::show);
        m_users = new UsersViewModel(m_siteManager, m_shell, m_commands, this);
        QObject::connect(m_users, &UsersViewModel::toast, m_toasts, &ToastHub::show);
        m_health = new HealthViewModel(m_siteManager, m_shell, this);
        // Tests start without a site; only tst_FirstRun wants first run.
        m_firstRun = new FirstRunViewModel(m_siteManager, m_coordinatorManager, this);
        m_firstRun->skip();
        m_matrices = new MatrixWindows(m_db, m_tileLayoutModel, this);
        m_siteManager->setSwitchGuard([this](const QString& question, std::function<void()> go,
                                             std::function<void()> cancelled) {
            m_matrices->leaveProfile(question, std::move(go), std::move(cancelled));
        });
        m_matrices->setCommands(m_commands);
        m_matrices->setToasts(m_toasts);
        m_matrices->setCameras(m_cameraModel);
        m_liveLayout = new LiveLayoutViewModel(m_tileLayoutModel, m_commands, m_toasts, this);
        m_liveLayout->setWindows(m_matrices);
        m_sitesView = new SitesViewModel(m_siteManager, m_coordinatorManager, this);
        m_connection = new ConnectionViewModel(m_db, m_siteManager, m_coordinatorManager, this);
        m_multiSite = new MultiSiteViewModel(m_siteManager, m_coordinatorManager, this);
        m_multiSite->followLayout(m_tileLayoutModel);
        m_statusInfo = new StatusInfoViewModel(m_siteManager, m_cameraModel, m_videoSinkRegistry, this);
        m_jobs->setCommands(m_commands);
        m_statusInfo->setJobs(m_jobs);
        m_layoutSites = new LayoutSitesViewModel(m_tileLayoutModel, m_siteManager, m_siteCameras,
                                                 m_coordinatorManager, m_commands, this);
        m_statusInfo->setLayoutSites(m_layoutSites, m_shell);
        m_statusInfo->setSiteFacts(m_siteFacts);
        m_layoutSites->setSiteFacts(m_siteFacts);
        m_accountSites = new AccountSitesViewModel(m_siteManager, this);

        QObject::connect(m_siteManager, &SiteManager::activeSiteChanged, this, [this]() {
            m_tileLayoutModel->setActiveSiteId(m_siteManager->activeSiteId());
        });
        QObject::connect(m_cameraModel, &CameraModel::cameraDeleted, m_tileLayoutModel,
                         &TileLayoutModel::removeTilesForCamera);
    }

    QmlInstance<ThumbnailCache>::set(m_thumbnailCache);
    QmlInstance<SiteManager>::set(m_siteManager);
    QmlInstance<CommandRegistry>::set(m_commands);
    QmlInstance<ShellViewModel>::set(m_shell);
    QmlInstance<StatusInfoViewModel>::set(m_statusInfo);
    QmlInstance<AuditViewModel>::set(m_audit);
    QmlInstance<CamerasViewModel>::set(m_cameras);
    QmlInstance<EventsViewModel>::set(m_eventsView);
    QmlInstance<ExportJobs>::set(m_jobs);
    QmlInstance<SearchViewModel>::set(m_search);
    QmlInstance<AppPrefs>::set(m_appPrefs);
    QmlInstance<AlertsViewModel>::set(m_alerts);
    QmlInstance<PreferencesModel>::set(m_preferences);
    QmlInstance<UsersViewModel>::set(m_users);
    QmlInstance<HealthViewModel>::set(m_health);
    QmlInstance<FirstRunViewModel>::set(m_firstRun);
    QmlInstance<ToastHub>::set(m_toasts);
    QmlInstance<MatrixWindows>::set(m_matrices);
    QmlInstance<LiveLayoutViewModel>::set(m_liveLayout);
    QmlInstance<SitesViewModel>::set(m_sitesView);
    QmlInstance<ConnectionViewModel>::set(m_connection);
    QmlInstance<MultiSiteViewModel>::set(m_multiSite);
    QmlInstance<LayoutSitesViewModel>::set(m_layoutSites);
    QmlInstance<AccountSitesViewModel>::set(m_accountSites);
    QmlInstance<SiteFacts>::set(m_siteFacts);
    QmlInstance<SiteBadgeEditViewModel>::set(m_siteBadgeEdit);
    QmlInstance<TimelineController>::set(m_timeline);
    QmlInstance<TimelineViewModel>::set(m_timelineBar);
    // Every test file starts in Live with all panels open.
    m_shell->setModalOpen(false);
    m_shell->setCurrentArea(QStringLiteral("live"));
    m_shell->setSidePanelVisible(true);
    m_shell->setInspectorVisible(true);
    m_shell->setTimelineVisible(true);
    m_shell->setFullScreen(false);
    QmlInstance<CoordinatorManager>::set(m_coordinatorManager);
    QmlInstance<CameraModel>::set(m_cameraModel);
    QmlInstance<SiteCameraDirectory>::set(m_siteCameras);
    QmlInstance<MatrixProfileModel>::set(m_matrixProfileModel);
    QmlInstance<TileLayoutModel>::set(m_tileLayoutModel);
    QmlInstance<OverlayPrefs>::set(m_overlayPrefs);
    QmlInstance<SourceModel>::set(m_sourceModel);
    QmlInstance<DestinationModel>::set(m_destinationModel);
    QmlInstance<PipelineModel>::set(m_pipelineModel);
    QmlInstance<PipelineGraphModel>::set(m_pipelineGraphModel);
    QmlInstance<RunModel>::set(m_runModel);
    QmlInstance<RecordingModel>::set(m_recordingModel);
    QmlInstance<EventModel>::set(m_eventModel);
    QmlInstance<VideoSinkRegistry>::set(m_videoSinkRegistry);
    if (!engine->imageProvider(QStringLiteral("icon")))
        engine->addImageProvider(QStringLiteral("icon"), new IconProvider);
    engine->rootContext()->setContextProperty("EmptyBackend", m_emptyBackend);
    engine->rootContext()->setContextProperty("RejectingBackend", m_rejectingBackend);
    engine->rootContext()->setContextProperty("ScenarioBackend", m_scenarioBackend);
    engine->rootContext()->setContextProperty("TestFactory", m_testFactory);
    engine->rootContext()->setContextProperty("TestFiles", m_testFiles);
}
