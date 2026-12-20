// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// The main window, with the system's own title bar and frame.
ApplicationWindow {
    id: root
    width: 1280
    height: 800
    minimumWidth: 1024
    minimumHeight: 640
    visible: true
    title: SiteManager.activeSiteName.length > 0 ? SiteManager.activeSiteName + " · Reeframe" : "Reeframe"
    color: Theme.bgApp
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fontM

    Component.onCompleted: {
        if (WindowPrefs.hasSavedGeometry) {
            root.x = WindowPrefs.x
            root.y = WindowPrefs.y
            root.width = WindowPrefs.width
            root.height = WindowPrefs.height
        }
        if (WindowPrefs.maximized)
            root.showMaximized()
    }

    // The last visibility before hiding or going full screen, since by the
    // time onVisibleChanged fires it has already moved on.
    property bool _wasMaximized: false
    onVisibilityChanged: {
        if (root.visibility === Window.Maximized)
            root._wasMaximized = true
        else if (root.visibility === Window.Windowed)
            root._wasMaximized = false
        Shell.fullScreen = root.visibility === Window.FullScreen
    }

    Connections {
        target: Shell
        function onFullScreenChanged() {
            if (Shell.fullScreen && root.visibility !== Window.FullScreen)
                root.showFullScreen()
            else if (!Shell.fullScreen && root.visibility === Window.FullScreen)
                root._wasMaximized ? root.showMaximized() : root.showNormal()
        }
    }

    function saveGeometry() {
        if (!root._wasMaximized && root.visibility !== Window.FullScreen) {
            WindowPrefs.x = root.x
            WindowPrefs.y = root.y
            WindowPrefs.width = root.width
            WindowPrefs.height = root.height
        }
        WindowPrefs.maximized = root._wasMaximized
    }

    // TrayManager hides the window on close instead of closing it, so this
    // catches a normal close; aboutToQuit covers quitting from the tray.
    onVisibleChanged: if (!root.visible) root.saveGeometry()

    Connections {
        target: Qt.application
        function onAboutToQuit() { root.saveGeometry() }
    }

    App {
        anchors.fill: parent
    }
}
