// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "CommandCatalog.h"
#include "CommandRegistry.h"
#include "KeyRouter.h"

#include <QKeyEvent>
#include <QSignalSpy>
#include <QTest>

namespace {

// Stand in for a focused text field, a widget dialog's field and the
// windows key events arrive at.
class QQuickTextInput : public QObject {
    Q_OBJECT
};
class QLineEdit : public QObject {
    Q_OBJECT
};
class QQuickWindow : public QObject {
    Q_OBJECT
};
class QWidgetWindow : public QObject {
    Q_OBJECT
};

bool press(KeyRouter& router, int key, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    QKeyEvent event(QEvent::KeyPress, key, mods);
    return router.handleKey(&event);
}

void release(KeyRouter& router, int key, Qt::KeyboardModifiers mods = Qt::NoModifier) {
    QKeyEvent event(QEvent::KeyRelease, key, mods);
    router.handleKey(&event);
}

} // namespace

class TestKeyRouter : public QObject {
    Q_OBJECT

  private slots:
    void init() {
        m_registry = new CommandRegistry(this);
        addDefaultCommands(m_registry);
        m_router = new KeyRouter(m_registry, this);
        m_focus = nullptr;
        m_router->setFocusObjectSource([this] { return m_focus; });
        m_spy = new QSignalSpy(m_registry, &CommandRegistry::triggered);
    }

    void cleanup() {
        delete m_spy;
        delete m_router;
        delete m_registry;
    }

    void shortcutRunsItsCommand() {
        QVERIFY(press(*m_router, Qt::Key_K, Qt::ControlModifier));
        QCOMPARE(m_spy->count(), 1);
        QCOMPARE(m_spy->at(0).at(0).toString(), QStringLiteral("search.open"));
    }

    void unknownKeyPassesThrough() {
        QVERIFY(!press(*m_router, Qt::Key_Q, Qt::ControlModifier));
        QCOMPARE(m_spy->count(), 0);
    }

    void doubleShiftOpensSearch() {
        press(*m_router, Qt::Key_Shift, Qt::ShiftModifier);
        release(*m_router, Qt::Key_Shift);
        press(*m_router, Qt::Key_Shift, Qt::ShiftModifier);
        release(*m_router, Qt::Key_Shift);
        QCOMPARE(m_spy->count(), 1);
        QCOMPARE(m_spy->at(0).at(0).toString(), QStringLiteral("search.open"));
    }

    void shiftWithAnotherKeyIsNotATap() {
        press(*m_router, Qt::Key_Shift, Qt::ShiftModifier);
        press(*m_router, Qt::Key_A, Qt::ShiftModifier);
        release(*m_router, Qt::Key_Shift);
        press(*m_router, Qt::Key_Shift, Qt::ShiftModifier);
        release(*m_router, Qt::Key_Shift);
        QCOMPARE(m_spy->count(), 0);
    }

    void slowShiftTapsDoNothing() {
        press(*m_router, Qt::Key_Shift, Qt::ShiftModifier);
        release(*m_router, Qt::Key_Shift);
        QTest::qWait(KeyRouter::kDoubleShiftMs + 100);
        press(*m_router, Qt::Key_Shift, Qt::ShiftModifier);
        release(*m_router, Qt::Key_Shift);
        QCOMPARE(m_spy->count(), 0);
    }

    void letterKeysStayInTextFields() {
        m_registry->setActiveScopes({QStringLiteral("live")});
        QQuickTextInput field;
        m_focus = &field;
        QVERIFY(!press(*m_router, Qt::Key_S));
        QVERIFY(!press(*m_router, Qt::Key_A, Qt::ControlModifier));
        // Commands that are not typing still work.
        QVERIFY(press(*m_router, Qt::Key_K, Qt::ControlModifier));
        QVERIFY(press(*m_router, Qt::Key_F1));
        m_focus = nullptr;
        QVERIFY(press(*m_router, Qt::Key_S));
        QCOMPARE(m_spy->count(), 3);
    }

    void lettersStayInAFileDialogsField() {
        m_registry->setActiveScopes({QStringLiteral("live")});
        QLineEdit field;
        m_focus = &field;
        QVERIFY(!press(*m_router, Qt::Key_T));
        QVERIFY(!press(*m_router, Qt::Key_A, Qt::ControlModifier));
        QCOMPARE(m_spy->count(), 0);
    }

    void onlyTheAppsWindowsRunCommands() {
        m_registry->setActiveScopes({QStringLiteral("live")});
        QQuickWindow app;
        QWidgetWindow dialog;
        app.installEventFilter(m_router);
        dialog.installEventFilter(m_router);
        QKeyEvent key(QEvent::KeyPress, Qt::Key_S, Qt::NoModifier);
        QCoreApplication::sendEvent(&dialog, &key);
        QCOMPARE(m_spy->count(), 0);
        QCoreApplication::sendEvent(&app, &key);
        QCOMPARE(m_spy->count(), 1);
    }

    void focusedControlsKeepActivationKeys() {
        m_registry->setActiveScopes({QStringLiteral("live"), QStringLiteral("timeline")});
        QObject button;
        m_focus = &button;
        QVERIFY(!press(*m_router, Qt::Key_Space));
        QVERIFY(!press(*m_router, Qt::Key_Return));
        QVERIFY(press(*m_router, Qt::Key_S));
        QObject matrix;
        matrix.setProperty("commandKeys", true);
        m_focus = &matrix;
        QVERIFY(press(*m_router, Qt::Key_Space));
        QCOMPARE(m_spy->at(1).at(0).toString(), QStringLiteral("playback.toggle"));
    }

    void aControlKeepsTheKeysItLists() {
        m_registry->setActiveScopes({QStringLiteral("live")});
        QObject chip;
        chip.setProperty("ownKeys", QVariantList{int(Qt::Key_Delete)});
        m_focus = &chip;
        QVERIFY(!press(*m_router, Qt::Key_Delete));
        // Other keys still run their commands.
        QVERIFY(press(*m_router, Qt::Key_S));
    }

    void shiftedSymbolsMatch() {
        m_registry->setActiveScopes({QStringLiteral("editor")});
        QVERIFY(press(*m_router, Qt::Key_Plus, Qt::ShiftModifier));
        QCOMPARE(m_spy->at(0).at(0).toString(), QStringLiteral("zoom.in"));
    }

  private:
    CommandRegistry* m_registry = nullptr;
    KeyRouter* m_router = nullptr;
    QObject* m_focus = nullptr;
    QSignalSpy* m_spy = nullptr;
};

QTEST_GUILESS_MAIN(TestKeyRouter)
#include "tst_KeyRouter.moc"
