# SPDX-FileCopyrightText: 2026 Mohammad Armoun
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.22)

project(ReeframeFrontend
    VERSION 0.4.1
    DESCRIPTION "Reeframe VMS Desktop Client"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# -- Qt auto-detection --
# Finds Qt from the standard online-installer layout automatically.
# An explicit -DCMAKE_PREFIX_PATH or Qt6_DIR (set by Qt Creator's kit or the
# command line) always takes precedence over this block.
if(NOT CMAKE_PREFIX_PATH AND NOT Qt6_DIR)
    file(GLOB _qt_candidates
        "$ENV{HOME}/Qt/6.*/gcc_64"   # Linux
        "$ENV{HOME}/Qt/6.*/macos"    # macOS
        "C:/Qt/6.*/msvc2022_64"      # Windows MSVC
        "C:/Qt/6.*/mingw*"           # Windows MinGW

    )
    list(SORT _qt_candidates ORDER DESCENDING)
    if(_qt_candidates)
        list(GET _qt_candidates 0 _qt_root)
        message(STATUS "Auto-detected Qt: ${_qt_root}")
        set(CMAKE_PREFIX_PATH "${_qt_root}" CACHE PATH "" FORCE)
    endif()
endif()

# -- Qt --
find_package(Qt6 6.8 REQUIRED COMPONENTS
    Widgets
    Quick
    QuickControls2
    Network
    Multimedia
    Sql
    Svg
    Test
    QuickTest
    LinguistTools
)
qt_standard_project_setup(REQUIRES 6.8)

include(cmake/QtFFmpeg.cmake)
include(cmake/QtKeychain.cmake)
include(cmake/LibDataChannel.cmake)

# With REEFRAME_BUNDLE_QT, `cmake --install` also copies the Qt libraries,
# plugins and QML modules the app uses next to it (see packaging/deb).
option(REEFRAME_BUNDLE_QT "Install the Qt runtime next to the app" OFF)

if(REEFRAME_BUNDLE_QT)
    # The installed binary finds the bundled Qt in ../lib and nothing else.
    set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH FALSE)
else()
    # Preserve build-time link paths (e.g. Qt from ~/Qt) in the installed binary's RPATH
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
endif()

# QML files in subdirectories (components/, views/, etc.) each need a qmldir.
qt_policy(SET QTP0004 NEW)

# -- QML module library --
# Holds every QML file plus the C++ types they bind to. Split out from the
# desktop executable so the Qt Quick Test runner (reeframe-fe-qmltests,
# see bottom of this file) can link the exact same "Reeframe" module instead
# of duplicating registration.
qt_add_library(reeframe-fe-core STATIC)

# `pragma Singleton` inside a .qml file is only a hint for the QML engine's
# own runtime loader (e.g. loose files opened via qmlscene). qt_add_qml_module's
# generated qmldir needs this CMake source property to actually write the
# "singleton" keyword, otherwise the type is registered as an ordinary
# (uninstantiated) component and every property access on it resolves to
# undefined at runtime with no load-time error.
set_source_files_properties(qml/DragSession.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)
set_source_files_properties(qml/PendingDeletes.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)
set_source_files_properties(qml/EventTypeColors.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

# Every QML file in the app must be listed in QML_FILES below.
qt_add_qml_module(reeframe-fe-core
    URI "Reeframe"
    VERSION 1.0
    # Ends in the URI so qmllint and qmlls find the module's qmldir.
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Reeframe"
    # Lets qmllint resolve the QtQuick and QtCore types the C++ types use,
    # such as QColor.
    DEPENDENCIES QtQuick
    QML_FILES
        qml/Main.qml
        qml/App.qml
        qml/DragSession.qml
        qml/PendingDeletes.qml
        qml/EventTypeColors.qml
        qml/StatusBar.qml
        qml/ui/UiToolTip.qml
        qml/ui/ToolbarButton.qml
        qml/ui/Keycap.qml
        qml/ui/ProNotice.qml
        qml/ui/UiComboBox.qml
        qml/ui/UiSpinBox.qml
        qml/ui/UiButton.qml
        qml/ui/MonthCalendar.qml
        qml/ui/TimeFields.qml
        qml/ui/DateTimePicker.qml
        qml/ui/TimeRangePicker.qml
        qml/ui/UiMenu.qml
        qml/ui/UiMenuItem.qml
        qml/ui/UiMenuSeparator.qml
        qml/ui/CommandMenuItem.qml
        qml/ui/UiSplitButton.qml
        qml/components/ProfileList.qml
        qml/components/LiveToolbar.qml
        qml/components/TemplateMenu.qml
        qml/components/MatrixWindow.qml
        qml/components/CameraWindow.qml
        qml/dialogs/ProfileDialogs.qml
        qml/dialogs/RemoveMatrixDialog.qml
        qml/dialogs/LeaveProfileDialog.qml
        qml/ui/UiSlider.qml
        qml/ui/UiSegmentedControl.qml
        qml/ui/UiChip.qml
        qml/ui/BrandLogo.qml
        qml/ui/UiProgressBar.qml
        qml/ui/UiBanner.qml
        qml/ui/ServerFingerprint.qml
        qml/views/ServerTrustView.qml
        qml/ui/UiTable.qml
        qml/ui/UiTree.qml
        qml/ui/UiDialog.qml
        qml/ui/UiTextField.qml
        qml/ui/UiSwitch.qml
        qml/areas/CamerasArea.qml
        qml/areas/CameraInspector.qml
        qml/areas/CameraDialogs.qml
        qml/areas/EventsArea.qml
        qml/areas/EventsInspector.qml
        qml/areas/SearchArea.qml
        qml/areas/SearchInspector.qml
        qml/areas/UsersArea.qml
        qml/areas/UsersInspector.qml
        qml/areas/HealthArea.qml
        qml/areas/HealthCard.qml
        qml/areas/FirstRunPage.qml
        qml/areas/CameraDiscoveryForm.qml
        qml/shell/RailButton.qml
        qml/shell/IconRail.qml
        qml/shell/AreaLayout.qml
        qml/shell/SectionList.qml
        qml/shell/ShellTopBar.qml
        qml/shell/AccountMenu.qml
        qml/shell/SettingsWindow.qml
        qml/shell/SettingsRow.qml
        qml/shell/ShortcutSheet.qml
        qml/shell/ToastStack.qml
        qml/shell/JobsPopup.qml
        qml/areas/LiveArea.qml
        qml/areas/AutomationArea.qml
        qml/areas/SitesArea.qml
        qml/areas/PlaceholderArea.qml
        qml/areas/AuditArea.qml
        qml/areas/AuditActivityPage.qml
        qml/areas/AuditTextPage.qml
        qml/areas/AuditRetentionPage.qml
        qml/areas/AuditInspector.qml
        qml/components/TblIcon.qml
        qml/components/StatusDot.qml
        qml/components/RecordingDot.qml
        qml/components/StatusBadge.qml
        qml/components/SearchBar.qml
        qml/components/ConfirmDialog.qml
        qml/components/TypeChip.qml
        qml/components/ToggleSwitch.qml
        qml/components/Checkbox.qml
        qml/components/Toast.qml
        qml/components/PendingDeleteQueue.qml
        qml/components/RunStatusBadge.qml
        qml/components/NodeResultRow.qml
        qml/components/CameraPanel.qml
        qml/components/RecordingsPanel.qml
        qml/components/RecordingCoverageBar.qml
        qml/components/RecordingSessionRow.qml
        qml/components/DateRangeCalendar.qml
        qml/components/TimelineBar.qml
        qml/components/MixedGridBand.qml
        qml/components/OtherSitesCameraList.qml
        qml/components/SiteBanners.qml
        qml/components/SiteBadge.qml
        qml/components/CameraTileOverlay.qml
        qml/components/HoverButton.qml
        qml/components/EmptyState.qml
        qml/components/CommandPalette.qml
        qml/components/DagCanvas.qml
        qml/components/DagEdge.qml
        qml/components/DagGeometry.js
        qml/components/DagNode.qml
        qml/components/NodeConfigPanel.qml
        qml/components/TransportConfigPanel.qml
        qml/components/TriggerConfigPanel.qml
        qml/components/ConditionConfigPanel.qml
        qml/components/ProblemsPanel.qml
        qml/components/PipelineEnableToggle.qml
        qml/dialogs/AddSiteDialog.qml
        qml/dialogs/RegisterSiteDialog.qml
        qml/dialogs/ConnectionSwitchDialog.qml
        qml/dialogs/SignOutAllDevicesDialog.qml
        qml/dialogs/SiteBadgeDialog.qml
        qml/dialogs/LayoutSitesPopup.qml
        qml/dialogs/LayoutSignInDialog.qml
        qml/dialogs/AddEndpointDialog.qml
        qml/dialogs/AddCoordinatorDialog.qml
        qml/dialogs/CoordinatorLoginDialog.qml
        qml/dialogs/AddSourceDialog.qml
        qml/dialogs/AddDestinationDialog.qml
        qml/dialogs/AddPipelineDialog.qml
        qml/dialogs/EditPipelineDialog.qml
        qml/dialogs/TriggerDialog.qml
        qml/views/PipelineEditorView.qml
        qml/views/RunDetailView.qml
        qml/views/LoginView.qml
        qml/dialogs/AddCameraDialog.qml
        qml/dialogs/EditCameraDialog.qml
        qml/views/FullCameraView.qml
        qml/tiles/CameraTile.qml
        qml/tiles/TileActionButton.qml
        qml/tiles/TileMark.qml
        qml/tiles/MapTile.qml
        qml/tiles/StatsTile.qml
        qml/views/MatrixView.qml

        qml/views/PipelineListView.qml
        qml/views/SourceListView.qml
        qml/views/DestinationListView.qml
        qml/views/SiteManagerView.qml
        qml/views/CoordinatorManagerView.qml
        qml/PipelineValidation.js
    SOURCES
        src/theme/ThemeManager.h
        src/theme/ThemeManager.cpp
        src/theme/IconProvider.h
        src/theme/IconProvider.cpp
        src/commands/CommandRegistry.h
        src/commands/CommandRegistry.cpp
        src/commands/CommandCatalog.h
        src/commands/CommandCatalog.cpp
        src/commands/KeyRouter.h
        src/commands/KeyRouter.cpp
        src/commands/CommandAction.h
        src/commands/CommandAction.cpp
        src/backend/ApiTypes.h
        src/backend/BackendClient.h
        src/backend/BackendClient.cpp
        src/backend/TlsPin.h
        src/backend/TlsPin.cpp
        src/backend/ApiError.h
        src/backend/ApiError.cpp
        src/backend/SiteManager.h
        src/backend/SiteManager.cpp
        src/backend/CoordinatorManager.h
        src/backend/CoordinatorManager.cpp
        src/backend/CoordinatorClient.h
        src/backend/CoordinatorClient.cpp
        src/database/AppDatabase.h
        src/database/AppDatabase.cpp
        src/database/SecretStore.h
        src/database/SecretStore.cpp
        src/models/CameraModel.h
        src/models/CameraModel.cpp
        src/models/MatrixProfileModel.h
        src/models/MatrixProfileModel.cpp
        src/models/ThumbnailCache.h
        src/models/ThumbnailCache.cpp
        src/models/TileLayoutModel.h
        src/models/TileLayoutModel.cpp
        src/models/SiteCameraDirectory.cpp
        src/models/SourceModel.h
        src/models/SourceModel.cpp
        src/models/DestinationModel.h
        src/models/DestinationModel.cpp
        src/models/PipelineModel.h
        src/models/PipelineModel.cpp
        src/models/PipelineGraphModel.h
        src/models/PipelineGraphModel.cpp
        src/models/JsonTime.h
        src/models/QmlInstance.h
        src/models/RunModel.h
        src/models/RunModel.cpp
        src/models/RecordingModel.h
        src/models/RecordingModel.cpp
        src/models/EventModel.h
        src/models/EventModel.cpp
        src/video/IVideoSink.h
        src/video/LiveViewLogging.h
        src/video/LiveViewLogging.cpp
        src/video/LiveTiming.h
        src/video/LiveTiming.cpp
        src/video/FfmpegVideo.h
        src/video/FfmpegVideo.cpp
        src/video/LiveDecoder.h
        src/video/LiveDecoder.cpp
        src/video/PinnedTlsTunnel.h
        src/video/PinnedTlsTunnel.cpp
        src/video/RecordingDecoder.h
        src/video/RecordingDecoder.cpp
        src/video/RecordingPlayback.h
        src/video/RecordingPlayback.cpp
        src/video/LiveVideoSink.h
        src/video/LiveVideoSink.cpp
        src/video/RestreamAuth.h
        src/video/RestreamAuth.cpp
        src/video/LiveTransport.h
        src/video/LiveTransport.cpp
        src/video/LivePackets.h
        src/video/LivePackets.cpp
        src/video/LiveCtl.h
        src/video/LiveCtl.cpp
        src/video/LiveSession.h
        src/video/LiveLink.h
        src/video/LiveLink.cpp
        src/video/LiveSession.cpp
        src/video/LiveSessions.h
        src/video/LiveSessions.cpp
        src/video/VideoSinkRegistry.h
        src/video/VideoSinkRegistry.cpp
        src/video/AuthenticatedRecordingDevice.h
        src/video/AuthenticatedRecordingDevice.cpp
        src/settings/OverlayPrefs.h
        src/settings/OverlayPrefs.cpp
        src/settings/WindowPrefs.h
        src/settings/WindowPrefs.cpp
        src/viewmodels/PipelineListViewModel.h
        src/viewmodels/PipelineListViewModel.cpp
        src/viewmodels/MatrixViewModel.h
        src/viewmodels/MatrixViewModel.cpp
        src/viewmodels/CameraTileState.h
        src/viewmodels/CameraTileState.cpp
        src/viewmodels/DateTimePickerModel.h
        src/viewmodels/DateTimePickerModel.cpp
        src/viewmodels/TimeRangePickerModel.h
        src/viewmodels/TimeRangePickerModel.cpp
        src/viewmodels/ToastHub.h
        src/viewmodels/ToastHub.cpp
        src/viewmodels/LiveLayoutViewModel.h
        src/viewmodels/LiveLayoutViewModel.cpp
        src/viewmodels/MatrixWindows.h
        src/viewmodels/MatrixWindows.cpp
        src/viewmodels/TileActions.h
        src/viewmodels/TileActions.cpp
        src/viewmodels/CamerasViewModel.h
        src/viewmodels/CamerasViewModel.cpp
        src/viewmodels/CameraFormViewModel.h
        src/viewmodels/CameraFormViewModel.cpp
        src/viewmodels/CameraDiscoveryViewModel.h
        src/viewmodels/CameraDiscoveryViewModel.cpp
        src/viewmodels/EventsViewModel.h
        src/viewmodels/EventsViewModel.cpp
        src/models/EventTypes.h
        src/models/ExportJobs.h
        src/models/ExportJobs.cpp
        src/viewmodels/SearchViewModel.h
        src/viewmodels/SearchViewModel.cpp
        src/settings/AppPrefs.h
        src/settings/AppPrefs.cpp
        src/viewmodels/PreferencesModel.h
        src/viewmodels/PreferencesModel.cpp
        src/viewmodels/UsersViewModel.h
        src/viewmodels/UsersViewModel.cpp
        src/viewmodels/HealthViewModel.h
        src/viewmodels/HealthViewModel.cpp
        src/viewmodels/FirstRunViewModel.h
        src/viewmodels/FirstRunViewModel.cpp
        src/viewmodels/AlertsViewModel.h
        src/viewmodels/AlertsViewModel.cpp
        src/ui/Sparkline.h
        src/ui/Sparkline.cpp
        src/ui/RoleTableModel.h
        src/ui/RoleTableModel.cpp
        src/ui/TreeListModel.h
        src/ui/TreeListModel.cpp
        src/ui/FocusOnSignal.h
        src/ui/FocusOnSignal.cpp
        src/viewmodels/ShellViewModel.h
        src/viewmodels/ShellViewModel.cpp
        src/viewmodels/StatusInfoViewModel.h
        src/viewmodels/StatusInfoViewModel.cpp
        src/viewmodels/AuditViewModel.h
        src/viewmodels/AuditViewModel.cpp
        src/viewmodels/TimelineController.h
        src/viewmodels/TimelineController.cpp
        src/viewmodels/TimelineViewModel.h
        src/viewmodels/TimelineViewModel.cpp
        src/viewmodels/SitesViewModel.h
        src/viewmodels/SitesViewModel.cpp
        src/viewmodels/ConnectionViewModel.h
        src/viewmodels/ConnectionViewModel.cpp
        src/viewmodels/MultiSiteViewModel.h
        src/viewmodels/MultiSiteViewModel.cpp
        src/viewmodels/LayoutSitesViewModel.h
        src/viewmodels/LayoutSitesViewModel.cpp
        src/models/SiteFacts.h
        src/models/SiteFacts.cpp
        src/viewmodels/SiteBadgeEditViewModel.h
        src/viewmodels/SiteBadgeEditViewModel.cpp
        src/viewmodels/AccountSitesViewModel.h
        src/viewmodels/AccountSitesViewModel.cpp
        src/models/CameraKey.h
)

# -- Include paths --
target_include_directories(reeframe-fe-core PUBLIC src/theme src/commands src/backend src/database src/models src/video src/settings src/viewmodels src/ui)

# -- Link --
target_link_libraries(reeframe-fe-core PUBLIC
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Network
    Qt6::Multimedia
    Qt6::Sql
    Qt6::Svg
    Qt6::Widgets
    QtFFmpeg::libs
    Reeframe::keychain
    Reeframe::datachannel
)

# -- Brand logos and app icons -- (logos for the QML, icons for windows and the tray)
qt_add_resources(reeframe-fe-core "brand"
    PREFIX "/brand"
    BASE "assets/brand"
    FILES
        assets/brand/logo/reeframe-symbol-color-on-dark.svg
        assets/brand/logo/reeframe-symbol-color-on-light.svg
        assets/brand/logo/reeframe-symbol-small-color-on-dark.svg
        assets/brand/logo/reeframe-symbol-small-color-on-light.svg
        assets/brand/logo/reeframe-horizontal-color-on-dark.svg
        assets/brand/logo/reeframe-horizontal-color-on-light.svg
        assets/brand/logo/reeframe-horizontal-small-color-on-dark.svg
        assets/brand/logo/reeframe-horizontal-small-color-on-light.svg
        assets/brand/logo/reeframe-wordmark-color-on-dark.svg
        assets/brand/logo/reeframe-wordmark-color-on-light.svg
        assets/brand/icons/reeframe-16.png
        assets/brand/icons/reeframe-24.png
        assets/brand/icons/reeframe-32.png
        assets/brand/icons/reeframe-48.png
        assets/brand/icons/reeframe-64.png
        assets/brand/icons/reeframe-128.png
        assets/brand/icons/reeframe-256.png
        assets/brand/icons/reeframe-512.png
)

# -- Tabler icon SVGs -- (consumed by TblIcon.qml, part of the qml module)
qt_add_resources(reeframe-fe-core "tabler_icons"
    PREFIX "/tb"
    BASE "assets/icons/tabler"
    FILES
        assets/icons/tabler/activity.svg
        assets/icons/tabler/folder-open.svg
        assets/icons/tabler/plug.svg
        assets/icons/tabler/circle-dot.svg
        assets/icons/tabler/device-desktop.svg
        assets/icons/tabler/sitemap.svg
        assets/icons/tabler/login.svg
        assets/icons/tabler/id-badge.svg
        assets/icons/tabler/palette.svg
        assets/icons/tabler/arrow-bar-left.svg
        assets/icons/tabler/arrow-bar-right.svg
        assets/icons/tabler/checks.svg
        assets/icons/tabler/walk.svg
        assets/icons/tabler/square-minus.svg
        assets/icons/tabler/square-check.svg
        assets/icons/tabler/square.svg
        assets/icons/tabler/arrow-down.svg
        assets/icons/tabler/arrow-up.svg
        assets/icons/tabler/rewind-backward-30.svg
        assets/icons/tabler/adjustments-horizontal.svg
        assets/icons/tabler/share.svg
        assets/icons/tabler/layout-board.svg
        assets/icons/tabler/stack-2.svg
        assets/icons/tabler/adjustments.svg
        assets/icons/tabler/alert-circle.svg
        assets/icons/tabler/alert-triangle.svg
        assets/icons/tabler/app-window.svg
        assets/icons/tabler/archive.svg
        assets/icons/tabler/arrow-back-up.svg
        assets/icons/tabler/arrow-big-up.svg
        assets/icons/tabler/arrow-forward-up.svg
        assets/icons/tabler/arrow-left.svg
        assets/icons/tabler/arrow-right.svg
        assets/icons/tabler/arrows-maximize.svg
        assets/icons/tabler/arrows-minimize.svg
        assets/icons/tabler/arrows-move.svg
        assets/icons/tabler/arrows-split.svg
        assets/icons/tabler/bell-ringing.svg
        assets/icons/tabler/bell.svg
        assets/icons/tabler/bolt.svg
        assets/icons/tabler/brackets.svg
        assets/icons/tabler/broadcast.svg
        assets/icons/tabler/building.svg
        assets/icons/tabler/calendar.svg
        assets/icons/tabler/camera-filled.svg
        assets/icons/tabler/camera.svg
        assets/icons/tabler/check.svg
        assets/icons/tabler/chevron-down.svg
        assets/icons/tabler/chevron-left.svg
        assets/icons/tabler/chevron-right.svg
        assets/icons/tabler/chevron-up.svg
        assets/icons/tabler/circle-check.svg
        assets/icons/tabler/circle-x.svg
        assets/icons/tabler/circle.svg
        assets/icons/tabler/clock.svg
        assets/icons/tabler/cloud.svg
        assets/icons/tabler/contrast.svg
        assets/icons/tabler/copy.svg
        assets/icons/tabler/cpu.svg
        assets/icons/tabler/crown.svg
        assets/icons/tabler/database.svg
        assets/icons/tabler/device-cctv.svg
        assets/icons/tabler/device-floppy.svg
        assets/icons/tabler/dots-vertical.svg
        assets/icons/tabler/dots.svg
        assets/icons/tabler/download.svg
        assets/icons/tabler/external-link.svg
        assets/icons/tabler/eye-off.svg
        assets/icons/tabler/eye.svg
        assets/icons/tabler/file-report.svg
        assets/icons/tabler/file-text.svg
        assets/icons/tabler/filter-cog.svg
        assets/icons/tabler/filter.svg
        assets/icons/tabler/folder-plus.svg
        assets/icons/tabler/folder.svg
        assets/icons/tabler/git-branch.svg
        assets/icons/tabler/git-merge.svg
        assets/icons/tabler/grid-dots.svg
        assets/icons/tabler/history-toggle.svg
        assets/icons/tabler/history.svg
        assets/icons/tabler/home.svg
        assets/icons/tabler/info-circle.svg
        assets/icons/tabler/key.svg
        assets/icons/tabler/keyboard.svg
        assets/icons/tabler/layout-columns.svg
        assets/icons/tabler/layout-grid-filled.svg
        assets/icons/tabler/layout-grid.svg
        assets/icons/tabler/layout-list.svg
        assets/icons/tabler/layout-sidebar-left-collapse.svg
        assets/icons/tabler/layout-sidebar-left-expand.svg
        assets/icons/tabler/layout-sidebar-right-collapse.svg
        assets/icons/tabler/layout-sidebar-right.svg
        assets/icons/tabler/link.svg
        assets/icons/tabler/list-details.svg
        assets/icons/tabler/loader-2.svg
        assets/icons/tabler/lock-open.svg
        assets/icons/tabler/lock.svg
        assets/icons/tabler/logout.svg
        assets/icons/tabler/maximize.svg
        assets/icons/tabler/message-2.svg
        assets/icons/tabler/microphone.svg
        assets/icons/tabler/minimize.svg
        assets/icons/tabler/minus.svg
        assets/icons/tabler/moon.svg
        assets/icons/tabler/pencil.svg
        assets/icons/tabler/photo.svg
        assets/icons/tabler/pin.svg
        assets/icons/tabler/player-pause.svg
        assets/icons/tabler/player-play.svg
        assets/icons/tabler/player-record.svg
        assets/icons/tabler/player-skip-back.svg
        assets/icons/tabler/player-skip-forward.svg
        assets/icons/tabler/player-stop.svg
        assets/icons/tabler/player-track-next.svg
        assets/icons/tabler/player-track-prev.svg
        assets/icons/tabler/plus.svg
        assets/icons/tabler/refresh.svg
        assets/icons/tabler/rewind-backward-10.svg
        assets/icons/tabler/rewind-forward-10.svg
        assets/icons/tabler/route.svg
        assets/icons/tabler/scissors.svg
        assets/icons/tabler/search.svg
        assets/icons/tabler/select-all.svg
        assets/icons/tabler/send.svg
        assets/icons/tabler/server.svg
        assets/icons/tabler/settings-filled.svg
        assets/icons/tabler/settings.svg
        assets/icons/tabler/shield-check.svg
        assets/icons/tabler/sun.svg
        assets/icons/tabler/timeline.svg
        assets/icons/tabler/trash.svg
        assets/icons/tabler/unlink.svg
        assets/icons/tabler/user-plus.svg
        assets/icons/tabler/user.svg
        assets/icons/tabler/users.svg
        assets/icons/tabler/video-off.svg
        assets/icons/tabler/video-plus.svg
        assets/icons/tabler/video.svg
        assets/icons/tabler/volume-off.svg
        assets/icons/tabler/volume.svg
        assets/icons/tabler/wifi.svg
        assets/icons/tabler/world.svg
        assets/icons/tabler/x.svg
        assets/icons/tabler/zoom-in.svg
        assets/icons/tabler/zoom-out.svg
        assets/icons/tabler/zoom-reset.svg
)

# -- Inter font (SIL Open Font License 1.1, see assets/fonts/OFL.txt) --
qt_add_resources(reeframe-fe-core "fonts"
    PREFIX "/fonts"
    BASE "assets/fonts"
    FILES
        assets/fonts/Inter-Regular.ttf
        assets/fonts/Inter-Medium.ttf
        assets/fonts/Inter-SemiBold.ttf
)

# -- Desktop application executable --
qt_add_executable(reeframe-fe
    src/main.cpp
    src/shell/TrayManager.h
    src/shell/TrayManager.cpp
)

target_include_directories(reeframe-fe PRIVATE src/shell)
target_compile_definitions(reeframe-fe PRIVATE REEFRAME_VERSION="${PROJECT_VERSION}")

target_link_libraries(reeframe-fe PRIVATE
    reeframe-fe-core
    reeframe-fe-coreplugin
    Qt6::Widgets
)

# -- Translations --
# lupdate scans reeframe-fe-core's QML_FILES (and any C++ sources) for
# qsTr() calls and merges newly-found/removed strings into the .ts files
# below; lrelease compiles them to .qm and embeds them as Qt resources
# under :/i18n/ in reeframe-fe. Supported languages: English and German.
qt_add_translations(reeframe-fe
    TS_FILES i18n/reeframe-fe_en.ts i18n/reeframe-fe_de.ts
    SOURCE_TARGETS reeframe-fe-core
)

# -- Platform --
set_target_properties(reeframe-fe PROPERTIES
    WIN32_EXECUTABLE                   TRUE
    MACOSX_BUNDLE                      TRUE
    MACOSX_BUNDLE_GUI_IDENTIFIER       io.reeframe.vms
    MACOSX_BUNDLE_BUNDLE_VERSION       ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
)

# Windows: embed ICO into the executable via CMake RC_ICONS
if(WIN32)
    set_target_properties(reeframe-fe PROPERTIES
        RC_ICONS "${CMAKE_CURRENT_SOURCE_DIR}/assets/brand/icons/reeframe.ico"
    )
endif()

# macOS: embed ICNS into the app bundle
if(APPLE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/brand/icons/reeframe.icns")
    set_target_properties(reeframe-fe PROPERTIES
        MACOSX_BUNDLE_ICON_FILE reeframe.icns
    )
    target_sources(reeframe-fe PRIVATE assets/brand/icons/reeframe.icns)
    set_source_files_properties(assets/brand/icons/reeframe.icns PROPERTIES
        MACOSX_PACKAGE_LOCATION Resources
    )
endif()

# Linux: install desktop entry and hicolor icons so the OS shows the correct icon
if(UNIX AND NOT APPLE)
    install(TARGETS reeframe-fe RUNTIME DESTINATION bin)
    install(FILES assets/io.reeframe.vms.desktop
        DESTINATION share/applications
    )
    foreach(SIZE 16 24 32 48 64 128 256 512)
        install(FILES "assets/brand/icons/reeframe-${SIZE}.png"
            DESTINATION "share/icons/hicolor/${SIZE}x${SIZE}/apps"
            RENAME "io.reeframe.vms.png"
        )
    endforeach()
    install(FILES assets/brand/icons/reeframe-icon.svg
        DESTINATION share/icons/hicolor/scalable/apps
        RENAME "io.reeframe.vms.svg"
    )

    if(REEFRAME_BUNDLE_QT)
        # Deploys the Qt libraries the binary links, the plugins of those
        # modules, the QML modules qmlimportscanner finds, and qt.conf. Qt's own
        # translations are left out because the app only loads its own.
        qt_generate_deploy_qml_app_script(
            TARGET reeframe-fe
            OUTPUT_SCRIPT reeframe_deploy_script
            NO_TRANSLATIONS
        )
        install(SCRIPT ${reeframe_deploy_script})
    endif()
endif()

# -- Qt Quick Test harness --
# Runs TestCase .qml files under tests/qml/ against the real "Reeframe" QML
# module (App.qml, MatrixView.qml, CameraTile.qml, ...) via qmltestrunner's
# QTest::mouseClick: synthetic events injected straight into Qt's own event
# queue, so the same test works unmodified under X11, Wayland, Windows, and
# macOS with no OS-level input-automation tool required.
enable_testing()

qt_add_executable(reeframe-fe-qmltests
    tests/cpp/main.cpp
    tests/cpp/TestSetup.h
    tests/cpp/TestSetup.cpp
    tests/cpp/FakeBackendServer.h
    tests/cpp/FakeBackendServer.cpp
    tests/cpp/TestTls.h
    tests/cpp/FakeBackendStore.h
    tests/cpp/FakeBackendStore.cpp
    tests/cpp/TestFactory.h
    tests/cpp/TestFactory.cpp
    tests/cpp/TestFiles.h
    tests/cpp/TestFiles.cpp
)

target_link_libraries(reeframe-fe-qmltests PRIVATE
    reeframe-fe-core
    reeframe-fe-coreplugin
    Qt6::QuickTest
    Qt6::Test
)

target_compile_definitions(reeframe-fe-qmltests PRIVATE
    QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/qml"
    REEFRAME_SCENARIO_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/scenario.json"
)

add_test(NAME qml_tests COMMAND reeframe-fe-qmltests)

# QtTest unit tests of the C++ view models, one executable per test file
# under tests/unit/. The reeframe-unit-tests target builds them all; ctest
# runs them.
add_custom_target(reeframe-unit-tests)
function(reeframe_add_unit_test name)
    qt_add_executable(${name} tests/unit/${name}.cpp ${ARGN})
    target_include_directories(${name} PRIVATE tests/cpp)
    target_link_libraries(${name} PRIVATE reeframe-fe-core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    # The tests that open windows need no display.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_dependencies(reeframe-unit-tests ${name})
endfunction()

reeframe_add_unit_test(tst_ThemeManager)
reeframe_add_unit_test(tst_IconProvider)
reeframe_add_unit_test(tst_CommandRegistry)
reeframe_add_unit_test(tst_KeyRouter)
reeframe_add_unit_test(tst_LiveTiming)
reeframe_add_unit_test(tst_VideoSink tests/cpp/TestClip.cpp)
reeframe_add_unit_test(tst_LiveDecoder tests/cpp/TestClip.cpp)
reeframe_add_unit_test(tst_RecordingDecoder tests/cpp/TestClip.cpp)
reeframe_add_unit_test(tst_RecordingPlayback tests/cpp/TestClip.cpp)
reeframe_add_unit_test(tst_CameraTileState)
reeframe_add_unit_test(tst_ShellViewModel)
reeframe_add_unit_test(tst_CommandAction)
reeframe_add_unit_test(tst_StatusInfoViewModel)
reeframe_add_unit_test(tst_ExportJobs)
reeframe_add_unit_test(tst_SecretStore)
reeframe_add_unit_test(tst_TlsPin
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_SetupToken
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_PinnedTlsTunnel
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_LiveTransport)
reeframe_add_unit_test(tst_LiveSessionReal)
reeframe_add_unit_test(tst_LiveSessions)
reeframe_add_unit_test(tst_BackendHealth)
reeframe_add_unit_test(tst_WebRtcFallback
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_MatrixWindows)
reeframe_add_unit_test(tst_MatrixViewModel)
reeframe_add_unit_test(tst_PipelineListViewModel
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_AuditViewModel
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_FakeBackendStore tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_CameraModel
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_TimelineViewModel
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_SitesViewModel
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_CoordinatorManager
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_ConnectionViewModel
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_MultiSiteViewModel
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_MixedLayouts)
reeframe_add_unit_test(tst_SiteCameraDirectory
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_LayoutSitesViewModel
    tests/cpp/FakeBackendServer.cpp tests/cpp/FakeBackendStore.cpp)
reeframe_add_unit_test(tst_DateTimePicker)
reeframe_add_unit_test(tst_TileLayoutModel)
reeframe_add_unit_test(tst_LiveLayoutViewModel)
reeframe_add_unit_test(tst_TileActions)
reeframe_add_unit_test(tst_BaseModels)
reeframe_add_unit_test(tst_UserFacingTexts)
# Reads the German .qm that lrelease writes for reeframe-fe, whose targets
# qt_add_translations makes at the end of this file.
cmake_language(DEFER CALL add_dependencies tst_UserFacingTexts release_translations)
target_compile_definitions(tst_UserFacingTexts PRIVATE REEFRAME_QM_DIR="${CMAKE_CURRENT_BINARY_DIR}")
# Every string lupdate found has a finished German translation.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME tst_GermanTranslations
             COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-translations.py
                     ${CMAKE_CURRENT_SOURCE_DIR}/i18n/reeframe-fe_de.ts)
endif()

# Screenshot comparison of key screens in dark and light, see
# tests/screenshots/README.md. Test-only, never installed.
qt_add_executable(reeframe-fe-screenshots
    tests/screenshots/main.cpp
    tests/screenshots/ScreenshotComparer.h
    tests/screenshots/ScreenshotComparer.cpp
    tests/cpp/TestSetup.h
    tests/cpp/TestSetup.cpp
    tests/cpp/FakeBackendServer.h
    tests/cpp/FakeBackendServer.cpp
    tests/cpp/TestTls.h
    tests/cpp/FakeBackendStore.h
    tests/cpp/FakeBackendStore.cpp
    tests/cpp/TestFactory.h
    tests/cpp/TestFactory.cpp
    tests/cpp/TestFiles.h
    tests/cpp/TestFiles.cpp
)
target_include_directories(reeframe-fe-screenshots PRIVATE tests/cpp)
target_compile_definitions(reeframe-fe-screenshots PRIVATE
    REEFRAME_SCENARIO_PATH="${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e/scenario.json"
)
target_link_libraries(reeframe-fe-screenshots PRIVATE
    reeframe-fe-core
    reeframe-fe-coreplugin
    Qt6::QuickTest
    Qt6::Test
)
target_compile_definitions(reeframe-fe-screenshots PRIVATE
    SCREENSHOT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/screenshots"
    SCREENSHOT_BASELINE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/screenshots/baselines"
    SCREENSHOT_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/screenshot-output"
)
qt_import_qml_plugins(reeframe-fe-screenshots)

# Backend stand-in for the end-to-end tests under tests/e2e/. Test-only,
# never installed.
qt_add_executable(reeframe-fe-fakebackend
    tests/e2e/fakebackend_main.cpp
    tests/cpp/FakeBackendServer.h
    tests/cpp/FakeBackendServer.cpp
    tests/cpp/TestTls.h
    tests/cpp/FakeBackendStore.h
    tests/cpp/FakeBackendStore.cpp
)
target_include_directories(reeframe-fe-fakebackend PRIVATE tests/cpp)
target_link_libraries(reeframe-fe-fakebackend PRIVATE Qt6::Core Qt6::Network)

# reeframe-fe-core's "Reeframe" QML module is a static plugin because it's
# built as its own library target, so each executable that links it (the
# desktop app and the test runner) must import the plugin itself.
qt_import_qml_plugins(reeframe-fe)
qt_import_qml_plugins(reeframe-fe-qmltests)
