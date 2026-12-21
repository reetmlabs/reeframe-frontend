// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "../ui"

// Audit: the activity log of the active site, compliance reports and how
// long entries are kept. Everything is always shown; when the server can't
// do something (a Community server and a Pro action) its answer appears
// where the user clicked. The data and every decision come from Audit.
AreaLayout {
    id: root

    readonly property string section: Shell.sections.audit || "activity"

    Component.onCompleted: Audit.activate()

    toolbar: Component {
        Row {
            spacing: Theme.spaceXs
            UiComboBox {
                objectName: "auditRange"
                label: qsTr("Time range")
                model: Audit.ranges
                value: Audit.range
                onChosen: v => Audit.range = v
            }
            SearchBar {
                objectName: "auditSearch"
                width: 220 * Theme.scale
                height: Theme.controlHeight
                leftPadding: Theme.spaceXl + Theme.spaceXs
                placeholderText: qsTr("Search activity")
                Accessible.name: qsTr("Search activity")
                text: Audit.query
                onTextEdited: Audit.query = text
                onAccepted: Audit.reload()
            }
            ToolbarButton {
                objectName: "auditExport"
                iconName: "download"
                text: qsTr("Export")
                showText: true
                onClicked: {
                    Shell.setSection("audit", "activity")
                    Audit.exportLog()
                }
            }
            ToolbarButton {
                objectName: "auditReports"
                iconName: "file-report"
                text: qsTr("Compliance report")
                showText: true
                onClicked: {
                    Shell.setSection("audit", "reports")
                    Audit.openReports()
                }
            }
        }
    }

    side: Component {
        SectionList {
            area: "audit"
            title: qsTr("Audit")
            sections: [
                { sectionId: "activity", title: qsTr("Activity"), icon: "list-details", count: -1 },
                { sectionId: "reports", title: qsTr("Reports"), icon: "file-report", count: -1 },
                { sectionId: "retention", title: qsTr("Retention"), icon: "archive", count: -1 }
            ]
        }
    }

    inspector: Component {
        AuditInspector {}
    }

    Loader {
        anchors.fill: parent
        sourceComponent: root.section === "reports" ? reportsPage
                       : root.section === "retention" ? retentionPage
                       : activityPage
    }

    Component {
        id: activityPage
        AuditActivityPage {}
    }

    Component {
        id: reportsPage
        AuditTextPage {
            objectName: "auditReportsPage"
            title: qsTr("Compliance reports")
            message: qsTr("Summaries of the activity log for a period, to hand to an auditor.")
            noticeSource: "reports"
            actionText: qsTr("Load reports")
            onAction: Audit.openReports()
            Component.onCompleted: Audit.openReports()
        }
    }

    Component {
        id: retentionPage
        AuditRetentionPage {}
    }
}
