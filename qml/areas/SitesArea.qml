// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// Sites: the servers this app connects to, either directly or through one
// Coordinator, never both. Switching asks first (ConnectionSwitchDialog).
AreaLayout {
    id: root

    readonly property string section: Shell.sections.sites || "sites"

    function pageFor(section) {
        return section === "coordinators" ? Qt.resolvedUrl("../views/CoordinatorManagerView.qml")
                                          : Qt.resolvedUrl("../views/SiteManagerView.qml")
    }

    side: Component {
        SectionList {
            area: "sites"
            title: qsTr("Sites")
            sections: [
                { sectionId: "sites", title: qsTr("Sites"), icon: "world", count: SiteManager.count },
                { sectionId: "coordinators", title: qsTr("Coordinator"), icon: "broadcast", count: -1 }
            ]
        }
    }

    onSectionChanged: stack.replace(null, root.pageFor(root.section))

    StackView {
        id: stack
        objectName: "sitesStack"
        anchors.fill: parent
        clip: true
        initialItem: root.pageFor(root.section)
        background: Rectangle { color: Theme.bgWork }
    }

    ConnectionSwitchDialog {}
    SignOutAllDevicesDialog {}
    SiteBadgeDialog {}
}
