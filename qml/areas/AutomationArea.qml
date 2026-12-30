// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

import QtQuick
import QtQuick.Controls.Basic

// Automation: pipelines, the sources that trigger them and the
// destinations they send to. A pipeline's editor and a run's details open
// on top of the list.
AreaLayout {
    id: root

    readonly property alias stack: stack
    readonly property string section: Shell.sections.automation || "pipelines"

    readonly property url page: section === "sources" ? Qt.resolvedUrl("../views/SourceListView.qml")
                              : section === "destinations" ? Qt.resolvedUrl("../views/DestinationListView.qml")
                              : Qt.resolvedUrl("../views/PipelineListView.qml")

    side: Component {
        SectionList {
            area: "automation"
            title: qsTr("Automation")
            sections: [
                { sectionId: "pipelines", title: qsTr("Pipelines"), icon: "route", count: PipelineModel.count },
                { sectionId: "sources", title: qsTr("Sources"), icon: "broadcast", count: SourceModel.count },
                { sectionId: "destinations", title: qsTr("Destinations"), icon: "send", count: DestinationModel.count }
            ]
        }
    }

    onPageChanged: stack.replace(null, root.page)

    StackView {
        id: stack
        objectName: "automationStack"
        anchors.fill: parent
        clip: true
        initialItem: root.page
        background: Rectangle { color: Theme.bgWork }
    }
}
