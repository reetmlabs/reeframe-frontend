// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "CommandAction.h"
#include "CommandCatalog.h"
#include "CommandRegistry.h"

#include <QSignalSpy>
#include <QTest>

class TestCommandAction : public QObject {
    Q_OBJECT

  private slots:
    void showsTheCommand() {
        CommandRegistry r(nullptr);
        addDefaultCommands(&r);
        CommandAction a(&r, QStringLiteral("view.inspector"));
        QCOMPARE(a.text(), QStringLiteral("Inspector"));
        QCOMPARE(a.iconSource(), QStringLiteral("qrc:/tb/layout-sidebar-right.svg"));
        QCOMPARE(a.toolTip(), QStringLiteral("Inspector  Ctrl+I"));
        QVERIFY(a.checkable());
        QVERIFY(a.enabled());
    }

    void followsRegistryChanges() {
        CommandRegistry r(nullptr);
        addDefaultCommands(&r);
        CommandAction a(&r, QStringLiteral("tile.snapshot"));
        QSignalSpy spy(&a, &CommandAction::changed);
        QVERIFY(!a.available());
        r.setActiveScopes({QStringLiteral("live")});
        QVERIFY(a.available());
        r.setEnabled(QStringLiteral("tile.snapshot"), false, QStringLiteral("Select a camera first"));
        QVERIFY(!a.enabled());
        QCOMPARE(a.toolTip(), QStringLiteral("Select a camera first"));
        QVERIFY(spy.count() >= 2);
        // Another command's change is not this one's.
        const int before = spy.count();
        r.setChecked(QStringLiteral("view.inspector"), true);
        QCOMPARE(spy.count(), before);
    }

    void triggerRunsTheCommand() {
        CommandRegistry r(nullptr);
        addDefaultCommands(&r);
        CommandAction a(&r, QStringLiteral("settings.open"));
        QSignalSpy spy(&r, &CommandRegistry::triggered);
        QVERIFY(a.trigger());
        QCOMPARE(spy.count(), 1);
    }

    void tellsWhenItsCommandRuns() {
        CommandRegistry r(nullptr);
        addDefaultCommands(&r);
        CommandAction a(&r, QStringLiteral("settings.open"));
        QSignalSpy spy(&a, &CommandAction::triggered);
        QVERIFY(r.trigger(QStringLiteral("settings.open")));
        QCOMPARE(spy.count(), 1);
        // Another command running is not this one.
        r.trigger(QStringLiteral("shortcuts.open"));
        QCOMPARE(spy.count(), 1);
    }
};

QTEST_GUILESS_MAIN(TestCommandAction)
#include "tst_CommandAction.moc"
