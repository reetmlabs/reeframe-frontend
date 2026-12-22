// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "CommandCatalog.h"
#include "CommandRegistry.h"
#include "ShellViewModel.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

class TestShellViewModel : public QObject {
    Q_OBJECT

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Shell Tests"));
        m_db = new AppDatabase(this);
    }

    void init() {
        for (const char* key : {"shell/area", "shell/sidePanel", "shell/inspector", "shell/timeline",
                                 "shell/section/automation", "shell/section/sites"})
            m_db->setPreference(QLatin1String(key), QStringLiteral(""));
        m_commands = new CommandRegistry(this);
        addDefaultCommands(m_commands);
    }

    void cleanup() { delete m_commands; }

    void startsInLiveWithEverythingOpen() {
        ShellViewModel shell(m_db, m_commands);
        QCOMPARE(shell.currentArea(), QStringLiteral("live"));
        QVERIFY(shell.sidePanelVisible() && shell.inspectorVisible() && shell.timelineVisible());
        QVERIFY(shell.hasTimeline());
        QCOMPARE(m_commands->activeScopes(), (QStringList{"live", "timeline"}));
        QVERIFY(m_commands->isChecked(QStringLiteral("view.inspector")));
    }

    void areaCommandsSwitchAreaAndScopes() {
        ShellViewModel shell(m_db, m_commands);
        QSignalSpy spy(&shell, &ShellViewModel::currentAreaChanged);
        QVERIFY(m_commands->trigger(QStringLiteral("area.cameras")));
        QCOMPARE(shell.currentArea(), QStringLiteral("cameras"));
        QCOMPARE(spy.count(), 1);
        QVERIFY(!shell.hasTimeline());
        QCOMPARE(m_commands->activeScopes(), QStringList{"list"});
        QVERIFY(!m_commands->isAvailable(QStringLiteral("tile.snapshot")));
    }

    void unknownAreaIsIgnored() {
        ShellViewModel shell(m_db, m_commands);
        shell.setCurrentArea(QStringLiteral("live"));
        shell.setCurrentArea(QStringLiteral("nowhere"));
        QCOMPARE(shell.currentArea(), QStringLiteral("live"));
    }

    void viewCommandsToggleAndCheck() {
        ShellViewModel shell(m_db, m_commands);
        m_commands->trigger(QStringLiteral("view.inspector"));
        QVERIFY(!shell.inspectorVisible());
        QVERIFY(!m_commands->isChecked(QStringLiteral("view.inspector")));
        m_commands->trigger(QStringLiteral("view.sidePanel"));
        QVERIFY(!shell.sidePanelVisible());
        m_commands->trigger(QStringLiteral("view.fullScreen"));
        QVERIFY(shell.fullScreen());
    }

    void choicesAreKept() {
        {
            ShellViewModel shell(m_db, m_commands);
            shell.setCurrentArea(QStringLiteral("automation"));
            shell.setTimelineVisible(false);
        }
        ShellViewModel again(m_db, m_commands);
        QCOMPARE(again.currentArea(), QStringLiteral("automation"));
        QVERIFY(!again.timelineVisible());
    }

    void modalPausesEveryShortcut() {
        ShellViewModel shell(m_db, m_commands);
        shell.setCurrentArea(QStringLiteral("live"));
        shell.setModalOpen(true);
        QVERIFY(m_commands->keysPaused());
        QVERIFY(m_commands->commandForKey(QKeySequence(Qt::Key_S)).isEmpty());
        QVERIFY(m_commands->commandForKey(QKeySequence(Qt::CTRL | Qt::Key_5)).isEmpty());
        shell.setModalOpen(false);
        QCOMPARE(m_commands->commandForKey(QKeySequence(Qt::Key_S)), QStringLiteral("tile.snapshot"));
    }

    void sectionsAreKeptPerArea() {
        {
            ShellViewModel shell(m_db, m_commands);
            QSignalSpy spy(&shell, &ShellViewModel::sectionsChanged);
            shell.setSection(QStringLiteral("automation"), QStringLiteral("sources"));
            shell.setSection(QStringLiteral("automation"), QStringLiteral("sources"));
            shell.setSection(QStringLiteral("nowhere"), QStringLiteral("x"));
            QCOMPARE(spy.count(), 1);
        }
        ShellViewModel again(m_db, m_commands);
        QCOMPARE(again.section(QStringLiteral("automation")), QStringLiteral("sources"));
        QCOMPARE(again.section(QStringLiteral("sites")), QString());
    }

    void areasListMatchesTheIconColumn() {
        ShellViewModel shell(m_db, m_commands);
        const QVariantList areas = shell.areas();
        QCOMPARE(areas.size(), 9);
        const QVariantMap first = areas.first().toMap();
        QCOMPARE(first.value("areaId").toString(), QStringLiteral("live"));
        QCOMPARE(first.value("shortcut").toString(), QStringLiteral("Ctrl+1"));
        QCOMPARE(areas.at(3).toMap().value("group").toString(), QStringLiteral("setup"));
        QVERIFY(areas.at(3).toMap().value("dividerBefore").toBool());
        QVERIFY(!areas.at(4).toMap().value("dividerBefore").toBool());
    }

    void permissionsHideAreas() {
        ShellViewModel shell(m_db, m_commands);
        shell.setCurrentArea(QStringLiteral("audit"));
        QCOMPARE(shell.currentArea(), QStringLiteral("audit"));
        QSignalSpy spy(&shell, &ShellViewModel::areasChanged);

        // A viewer: the setup areas it can't read disappear, and so does the
        // one it was on.
        shell.setPermissions({QStringLiteral("cameras.read"), QStringLiteral("live.view"),
                              QStringLiteral("recordings.read"), QStringLiteral("events.read"),
                              QStringLiteral("layouts.read")},
                             true);
        QCOMPARE(spy.count(), 1);
        QStringList ids;
        for (const QVariant& a : shell.areas())
            ids << a.toMap().value("areaId").toString();
        QCOMPARE(ids, (QStringList{"live", "search", "events", "cameras", "sites"}));
        QCOMPARE(shell.currentArea(), QStringLiteral("live"));
        QVERIFY(!m_commands->isEnabled(QStringLiteral("area.audit")));
        QVERIFY(m_commands->disabledReason(QStringLiteral("area.audit")).contains("Audit"));
        shell.setCurrentArea(QStringLiteral("users"));
        QCOMPARE(shell.currentArea(), QStringLiteral("live"));

        // An operator sees System health (health.read) but not Users or Audit.
        shell.setPermissions({QStringLiteral("live.view"), QStringLiteral("pipelines.read"),
                              QStringLiteral("health.read")},
                             true);
        ids.clear();
        for (const QVariant& a : shell.areas())
            ids << a.toMap().value("areaId").toString();
        QCOMPARE(ids, (QStringList{"live", "automation", "sites", "health"}));

        // Unknown permissions (an older backend) hide nothing.
        shell.setPermissions({}, false);
        QCOMPARE(shell.areas().size(), 9);
        QVERIFY(m_commands->isEnabled(QStringLiteral("area.audit")));
    }

  private:
    AppDatabase* m_db = nullptr;
    CommandRegistry* m_commands = nullptr;
};

QTEST_GUILESS_MAIN(TestShellViewModel)
#include "tst_ShellViewModel.moc"
