// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include <QApplication>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScreen>
#include <QTranslator>
#include <QtQml/qqmlextensionplugin.h>

// The "Reeframe" QML module lives in the reeframe-fe-core static library
// (shared with the Qt Quick Test runner, see tests/cpp/main.cpp). Static QML
// plugins aren't auto-discovered by qmlimportscanner unless their QML_FILES
// are scanned for this exact target, so the plugin is imported explicitly.
Q_IMPORT_QML_PLUGIN(ReeframePlugin)

#include "AppDatabase.h"
#include "SecretStore.h"
#include "CameraModel.h"
#include "CommandCatalog.h"
#include "CommandRegistry.h"
#include "CoordinatorManager.h"
#include "DestinationModel.h"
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
#include "ThumbnailCache.h"
#include "TileLayoutModel.h"
#include "IconProvider.h"
#include "KeyRouter.h"
#include "ThemeManager.h"
#include "TrayManager.h"
#include "VideoSinkRegistry.h"
#include "WindowPrefs.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("Reeframe VMS");
    app.setApplicationVersion(QStringLiteral(REEFRAME_VERSION));
    app.setOrganizationName("Reeframe");
    app.setOrganizationDomain("io.reeframe");

    app.setQuitOnLastWindowClosed(false);
    app.setDesktopFileName("io.reeframe.vms");
    QQuickStyle::setStyle("Basic");

    QIcon appIcon;
    for (const int size : {16, 24, 32, 48, 64, 128, 256, 512})
        appIcon.addFile(QStringLiteral(":/brand/icons/reeframe-%1.png").arg(size), QSize(size, size));
    app.setWindowIcon(appIcon);

    auto* db = new AppDatabase(&app);
    // Sign-in tokens go to the system keychain when it answers in time.
    if (qEnvironmentVariableIsEmpty("REEFRAME_NO_KEYCHAIN"))
        db->secrets()->useKeychain(new KeychainBackend(db));
    auto* coordinatorManager = new CoordinatorManager(db, &app);
    auto* siteManager = new SiteManager(db, coordinatorManager, &app);
    auto* siteFacts = new SiteFacts(db, siteManager, &app);
    auto* thumbnailCache = new ThumbnailCache(siteManager, &app);
    auto* cameraModel = new CameraModel(siteManager, &app);
    auto* siteCameras = new SiteCameraDirectory(siteManager, &app);
    cameraModel->setSiteCameras(siteCameras);
    cameraModel->setSiteFacts(siteFacts);
    auto* matrixProfileModel = new MatrixProfileModel(db, &app);
    auto* tileLayoutModel = new TileLayoutModel(db, &app);
    tileLayoutModel->setSiteNameResolver(
        [siteManager](const QString& id) { return siteManager->siteName(id); });
    auto* overlayPrefs = new OverlayPrefs(db, &app);
    auto* sourceModel = new SourceModel(siteManager, &app);
    auto* destinationModel = new DestinationModel(siteManager, &app);
    auto* pipelineModel = new PipelineModel(siteManager, &app);
    auto* pipelineGraphModel = new PipelineGraphModel(siteManager, &app);
    auto* runModel = new RunModel(siteManager, &app);
    auto* recordingModel = new RecordingModel(siteManager, &app);
    auto* eventModel = new EventModel(siteManager, &app);
    auto* videoSinkRegistry = new VideoSinkRegistry(&app);
    auto* windowPrefs = new WindowPrefs(db, &app);
    auto* commands = new CommandRegistry(&app);
    addDefaultCommands(commands);
    app.installEventFilter(new KeyRouter(commands, &app));
    auto* shell = new ShellViewModel(db, commands, &app);
    shell->followSite(siteManager);
    auto* statusInfo = new StatusInfoViewModel(siteManager, cameraModel, videoSinkRegistry, &app);

    QObject::connect(siteManager, &SiteManager::activeSiteChanged,
                     [siteManager, tileLayoutModel]() {
                         tileLayoutModel->setActiveSiteId(siteManager->activeSiteId());
                     });
    // The Linux installer writes this file to give a fresh install its first site.
    // REEFRAME_FRONTEND_DEFAULTS names another file, for the end-to-end tests.
    siteManager->importDefaultSites(qEnvironmentVariable(
        "REEFRAME_FRONTEND_DEFAULTS", QStringLiteral("/etc/reeframe/frontend-defaults.json")));
    tileLayoutModel->setActiveSiteId(siteManager->activeSiteId());

    QObject::connect(pipelineModel, &PipelineModel::triggered, runModel,
                     &RunModel::pipelineTriggered);

    // A deleted camera must not leave a tile pointing at it.
    QObject::connect(cameraModel, &CameraModel::cameraDeleted, tileLayoutModel,
                     &TileLayoutModel::removeTilesForCamera);

    // Kept alive for the lifetime of main() since QApplication only holds a
    // pointer to an installed QTranslator, not ownership of it.
    QTranslator translator;
    if (translator.load(QLocale::system(), "reeframe-fe", "_", ":/i18n"))
        app.installTranslator(&translator);

    // Sizes follow the screen the window is on; start from the primary one
    // so the first frame is already right.
    auto* theme = ThemeManager::instance();
    if (QGuiApplication::primaryScreen())
        theme->setScreenSize(QGuiApplication::primaryScreen()->size());
    ThemeManager::loadFonts();
    QGuiApplication::setFont(theme->appFont());
    QObject::connect(theme, &ThemeManager::scaleChanged, &app,
                     [theme]() { QGuiApplication::setFont(theme->appFont()); });

    QQmlApplicationEngine engine;
    engine.addImportPath(QLibraryInfo::path(QLibraryInfo::QmlImportsPath));
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider);
    QmlInstance<ThumbnailCache>::set(thumbnailCache);
    QmlInstance<SiteManager>::set(siteManager);
    QmlInstance<CoordinatorManager>::set(coordinatorManager);
    QmlInstance<CameraModel>::set(cameraModel);
    QmlInstance<SiteCameraDirectory>::set(siteCameras);
    QmlInstance<MatrixProfileModel>::set(matrixProfileModel);
    QmlInstance<TileLayoutModel>::set(tileLayoutModel);
    QmlInstance<OverlayPrefs>::set(overlayPrefs);
    QmlInstance<SourceModel>::set(sourceModel);
    QmlInstance<DestinationModel>::set(destinationModel);
    QmlInstance<PipelineModel>::set(pipelineModel);
    QmlInstance<PipelineGraphModel>::set(pipelineGraphModel);
    QmlInstance<RunModel>::set(runModel);
    QmlInstance<RecordingModel>::set(recordingModel);
    QmlInstance<EventModel>::set(eventModel);
    QmlInstance<VideoSinkRegistry>::set(videoSinkRegistry);
    QmlInstance<WindowPrefs>::set(windowPrefs);
    QmlInstance<CommandRegistry>::set(commands);
    QmlInstance<ShellViewModel>::set(shell);
    QmlInstance<StatusInfoViewModel>::set(statusInfo);
    auto* toasts = new ToastHub(&app);
    QmlInstance<ToastHub>::set(toasts);
    auto* audit = new AuditViewModel(siteManager, &app);
    QObject::connect(audit, &AuditViewModel::toast, toasts, &ToastHub::show);
    QmlInstance<AuditViewModel>::set(audit);
    auto* cameras = new CamerasViewModel(cameraModel, siteManager, commands, &app);
    QObject::connect(cameras, &CamerasViewModel::toast, toasts, &ToastHub::show);
    QmlInstance<CamerasViewModel>::set(cameras);
    auto* jobs = new ExportJobs(siteManager, db, &app);
    QObject::connect(jobs, &ExportJobs::finished, toasts, &ToastHub::show);
    QmlInstance<ExportJobs>::set(jobs);
    jobs->setCommands(commands);
    statusInfo->setJobs(jobs);
    auto* events = new EventsViewModel(siteManager, cameraModel, shell, jobs, &app);
    QObject::connect(events, &EventsViewModel::toast, toasts, &ToastHub::show);
    QmlInstance<EventsViewModel>::set(events);
    auto* search = new SearchViewModel(siteManager, cameraModel, shell, commands, jobs, &app);
    QObject::connect(search, &SearchViewModel::toast, toasts, &ToastHub::show);
    QmlInstance<SearchViewModel>::set(search);
    auto* appPrefs = new AppPrefs(db, theme, &app);
    QmlInstance<AppPrefs>::set(appPrefs);
    auto* alerts = new AlertsViewModel(siteManager, cameraModel, appPrefs, toasts, commands, &app);
    alerts->setEvents(events, shell);
    QmlInstance<AlertsViewModel>::set(alerts);
    auto* preferences = new PreferencesModel(appPrefs, overlayPrefs, siteManager, commands, &app);
    QObject::connect(preferences, &PreferencesModel::toast, toasts, &ToastHub::show);
    QmlInstance<PreferencesModel>::set(preferences);
    auto* users = new UsersViewModel(siteManager, shell, commands, &app);
    QObject::connect(users, &UsersViewModel::toast, toasts, &ToastHub::show);
    QmlInstance<UsersViewModel>::set(users);
    auto* health = new HealthViewModel(siteManager, shell, &app);
    QObject::connect(health, &HealthViewModel::toast, toasts, &ToastHub::show);
    QmlInstance<HealthViewModel>::set(health);
    QmlInstance<FirstRunViewModel>::set(new FirstRunViewModel(siteManager, coordinatorManager, &app));
    auto* matrices = new MatrixWindows(db, tileLayoutModel, &app);
    matrices->setCommands(commands);
    matrices->setToasts(toasts);
    matrices->setCameras(cameraModel);
    QmlInstance<MatrixWindows>::set(matrices);
    siteManager->setSwitchGuard([matrices](const QString& question, std::function<void()> go,
                                           std::function<void()> cancelled) {
        matrices->leaveProfile(question, std::move(go), std::move(cancelled));
    });
    auto* liveLayout = new LiveLayoutViewModel(tileLayoutModel, commands, toasts, &app);
    liveLayout->setWindows(matrices);
    QmlInstance<LiveLayoutViewModel>::set(liveLayout);
    QmlInstance<SitesViewModel>::set(new SitesViewModel(siteManager, coordinatorManager, &app));
    QmlInstance<ConnectionViewModel>::set(
        new ConnectionViewModel(db, siteManager, coordinatorManager, &app));
    auto* multiSite = new MultiSiteViewModel(siteManager, coordinatorManager, &app);
    multiSite->followLayout(tileLayoutModel);
    QmlInstance<MultiSiteViewModel>::set(multiSite);
    auto* layoutSites = new LayoutSitesViewModel(tileLayoutModel, siteManager, siteCameras,
                                                 coordinatorManager, commands, &app);
    statusInfo->setLayoutSites(layoutSites, shell);
    statusInfo->setSiteFacts(siteFacts);
    layoutSites->setSiteFacts(siteFacts);
    QmlInstance<LayoutSitesViewModel>::set(layoutSites);
    QmlInstance<AccountSitesViewModel>::set(new AccountSitesViewModel(siteManager, &app));
    QmlInstance<SiteFacts>::set(siteFacts);
    QmlInstance<SiteBadgeEditViewModel>::set(new SiteBadgeEditViewModel(siteFacts, siteManager, &app));
    auto* timelineController = new TimelineController(&app);
    QmlInstance<TimelineController>::set(timelineController);
    auto* timelineBar =
        new TimelineViewModel(timelineController, siteManager, cameraModel, commands, &app);
    timelineBar->setLayout(tileLayoutModel);
    timelineBar->setSiteFacts(siteFacts);
    QmlInstance<TimelineViewModel>::set(timelineBar);

    engine.loadFromModule("Reeframe", "Main");
    if (engine.rootObjects().isEmpty())
        return -1;

    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    if (window) {
        window->setIcon(appIcon);
        QObject::connect(window, &QWindow::screenChanged, theme, [theme](QScreen* screen) {
            if (screen)
                theme->setScreenSize(screen->size());
        });
        auto* tray = new TrayManager(window, &app);
        tray->setQuitGuard([matrices] { return matrices->requestQuit(); });
        alerts->setWindow(window);
        QObject::connect(alerts, &AlertsViewModel::desktopNotify, tray, &TrayManager::notify);
        QObject::connect(alerts, &AlertsViewModel::changed, tray,
                         [tray, alerts] { tray->setAlertBadge(alerts->count() > 0); });
    }

    return app.exec();
}
