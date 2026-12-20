// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "CommandCatalog.h"
#include "CommandRegistry.h"

#include <QSignalSpy>
#include <QTest>

class TestCommandRegistry : public QObject {
    Q_OBJECT

  private slots:
    void catalogHasUniqueIdsAndIcons() {
        CommandRegistry r(nullptr);
        addDefaultCommands(&r);
        QVERIFY(r.rowCount() > 50);
        QSet<QString> ids;
        for (const Command& c : r.commands()) {
            QVERIFY2(!ids.contains(c.id), qPrintable(c.id));
            ids.insert(c.id);
            QVERIFY2(!c.text.isEmpty(), qPrintable(c.id));
            QVERIFY2(!c.icon.isEmpty(), qPrintable(c.id));
        }
    }

    void noTwoCommandsShareAKeyInOneScope() {
        CommandRegistry r(nullptr);
        addDefaultCommands(&r);
        QHash<QString, QString> seen;
        for (const Command& c : r.commands())
            for (const QKeySequence& k : c.keys) {
                const QString key = c.scope + QLatin1Char('|') + k.toString();
                QVERIFY2(!seen.contains(key), qPrintable(c.id + " and " + seen.value(key)));
                seen.insert(key, c.id);
            }
    }

    void triggerEmitsOnlyWhenAvailable() {
        CommandRegistry r(nullptr);
        addDefaultCommands(&r);
        QSignalSpy spy(&r, &CommandRegistry::triggered);
        QVERIFY(r.trigger(QStringLiteral("settings.open")));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("settings.open"));

        // Scoped commands wait for their scope.
        QVERIFY(!r.trigger(QStringLiteral("tile.snapshot")));
        r.setActiveScopes({QStringLiteral("live")});
        QVERIFY(r.trigger(QStringLiteral("tile.snapshot")));

        r.setEnabled(QStringLiteral("tile.snapshot"), false, QStringLiteral("No camera selected"));
        QVERIFY(!r.trigger(QStringLiteral("tile.snapshot")));
        QCOMPARE(r.disabledReason(QStringLiteral("tile.snapshot")), QStringLiteral("No camera selected"));
        QCOMPARE(spy.count(), 2);
        QVERIFY(!r.trigger(QStringLiteral("no.such.command")));
    }

    void keysResolveByScope() {
        CommandRegistry r(nullptr);
        addDefaultCommands(&r);
        const QKeySequence ctrlS(Qt::CTRL | Qt::Key_S);
        QCOMPARE(r.commandForKey(ctrlS), QString());
        r.setActiveScopes({QStringLiteral("live")});
        QCOMPARE(r.commandForKey(ctrlS), QStringLiteral("layout.save"));
        r.setActiveScopes({QStringLiteral("editor")});
        QCOMPARE(r.commandForKey(ctrlS), QStringLiteral("editor.save"));
        QCOMPARE(r.commandForKey(QKeySequence(Qt::CTRL | Qt::Key_K)), QStringLiteral("search.open"));
    }

    void changesUpdateTheModel() {
        CommandRegistry r(nullptr);
        addDefaultCommands(&r);
        QSignalSpy spy(&r, &QAbstractItemModel::dataChanged);
        r.setChecked(QStringLiteral("view.inspector"), true);
        QCOMPARE(spy.count(), 1);
        r.setChecked(QStringLiteral("view.inspector"), true);
        QCOMPARE(spy.count(), 1);
        QVERIFY(r.isChecked(QStringLiteral("view.inspector")));
        QCOMPARE(r.shortcutText(QStringLiteral("view.inspector")), QStringLiteral("Ctrl+I"));
    }

    void keyCapsSplitTheChord() {
        QCOMPARE(CommandRegistry::keyCaps(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O)),
                 (QStringList{QStringLiteral("Ctrl"), QStringLiteral("Shift"), QStringLiteral("O")}));
        QCOMPARE(CommandRegistry::keyCaps(QKeySequence(Qt::CTRL | Qt::Key_Plus)),
                 (QStringList{QStringLiteral("Ctrl"), QStringLiteral("+")}));
        QCOMPARE(CommandRegistry::keyCaps(QKeySequence(Qt::Key_F1)), QStringList{QStringLiteral("F1")});
    }

    void sheetGroupsCommandsAndMarksTheActiveScope() {
        CommandRegistry registry(nullptr);
        addDefaultCommands(&registry);
        registry.setActiveScopes({QStringLiteral("live")});
        const QVariantList sheet = registry.shortcutSheet();
        QVERIFY(sheet.size() >= 4);

        const QVariantMap global = sheet.first().toMap();
        QCOMPARE(global.value("title").toString(), QStringLiteral("Global"));
        QVERIFY(global.value("active").toBool());
        const QVariantMap search = global.value("rows").toList().first().toMap();
        QCOMPARE(search.value("commandId").toString(), QStringLiteral("search.open"));
        QCOMPARE(search.value("keys").toList().size(), 2);

        bool sawLive = false;
        for (const QVariant& g : sheet) {
            const QVariantMap group = g.toMap();
            const QVariantList rows = group.value("rows").toList();
            if (group.value("title").toString() == QStringLiteral("Live")) {
                sawLive = true;
                QVERIFY(group.value("active").toBool());
                // The nine profile keys share one row, and 1 still loads profile 1.
                int profileRows = 0;
                for (const QVariant& r : rows)
                    profileRows += r.toMap().value("commandId").toString().startsWith("profile.");
                QCOMPARE(profileRows, 1);
            } else if (group.value("title").toString() == QStringLiteral("Pipeline editor")) {
                QVERIFY(!group.value("active").toBool());
            }
        }
        QVERIFY(sawLive);
        QCOMPARE(registry.commandForKey(QKeySequence(Qt::Key_1)), QStringLiteral("profile.load1"));
    }
};

QTEST_GUILESS_MAIN(TestCommandRegistry)
#include "tst_CommandRegistry.moc"
