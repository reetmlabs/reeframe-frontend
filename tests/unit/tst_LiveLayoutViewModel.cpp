// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "CommandCatalog.h"
#include "CommandRegistry.h"
#include "LiveLayoutViewModel.h"
#include "MatrixWindows.h"
#include "TileLayoutModel.h"
#include "ToastHub.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QUuid>

class TestLiveLayoutViewModel : public QObject {
    Q_OBJECT

    AppDatabase* m_db = nullptr;
    TileLayoutModel* m_layout = nullptr;
    CommandRegistry* m_commands = nullptr;
    ToastHub* m_toasts = nullptr;
    LiveLayoutViewModel* m_vm = nullptr;
    MatrixWindows* m_windows = nullptr;
    QString m_site;

    void place(const QString& camera) {
        m_layout->assignCamera(m_layout->addTile(), camera);
    }
    QStringList sections() const {
        QStringList out;
        for (const auto& r : m_vm->profiles()->rows())
            out << r.section + ":" + r.name + ":" + r.shortcut;
        return out;
    }

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Live Layout Tests"));
        m_db = new AppDatabase(this);
        m_layout = new TileLayoutModel(m_db, this);
        m_commands = new CommandRegistry(this);
        addDefaultCommands(m_commands);
        m_commands->setActiveScopes({"live"});
        m_toasts = new ToastHub(this);
        m_windows = new MatrixWindows(m_db, m_layout, this);
        m_windows->setCommands(m_commands);
        m_vm = new LiveLayoutViewModel(m_layout, m_commands, m_toasts, this);
        m_vm->setWindows(m_windows);
    }

    void init() {
        m_site = QUuid::createUuid().toString();
        m_layout->setActiveSiteId(m_site);
        m_vm->setEditMode(false);
    }

    void theToolbarFollowsTheLayout() {
        QCOMPARE(m_vm->templateText(), QStringLiteral("Custom"));
        QVERIFY(m_vm->hasProfile());
        QVERIFY(!m_vm->dirty());
        QVERIFY(!m_commands->isEnabled("layout.save"));
        QCOMPARE(m_commands->disabledReason("layout.save"), QStringLiteral("No unsaved changes"));
        QVERIFY(m_commands->isEnabled("layout.saveAs"));
        QVERIFY(m_commands->isEnabled("matrix.float"));
        m_vm->applyTemplate("3x3");
        QCOMPARE(m_vm->templateText(), QStringLiteral("3×3"));
        QVERIFY(m_vm->dirty());
        QVERIFY(m_commands->isEnabled("layout.save"));
        const QVariantList templates = m_vm->templates();
        QCOMPARE(templates.size(), 9);
        QCOMPARE(templates.last().toMap().value("id").toString(), QStringLiteral("custom"));
        QVERIFY(templates.at(2).toMap().value("current").toBool());
    }

    void floatingFollowsTheProfilesOwnMatrix() {
        QVERIFY(!m_vm->floating());
        m_commands->trigger("matrix.float");
        QVERIFY(m_vm->floating());
        QVERIFY(m_windows->mainMatrix()->floating());
        QVERIFY(m_commands->isChecked("matrix.float"));
        m_vm->setFloatFullScreen(true);
        QVERIFY(m_vm->floatFullScreen());
        m_vm->setFloating(false);
        QVERIFY(!m_vm->floating());
        QVERIFY(!m_vm->floatFullScreen());
    }

    void saveAndDirtyCoverEveryMatrix() {
        const QString extra = m_windows->newMatrix();
        QVERIFY(!extra.isEmpty());
        QVERIFY(!m_vm->dirty());
        MatrixEntry* e = m_windows->entry(extra);
        e->addCamera("cam-x");
        QVERIFY(m_vm->dirty());
        QVERIFY(m_commands->isEnabled("layout.save"));
        QVERIFY(m_vm->profiles()->rows().first().dirty);
        m_commands->trigger("layout.save");
        QVERIFY(!m_vm->dirty());
    }

    void commandsSaveEditAndAskForTheMenus() {
        m_commands->trigger("layout.edit");
        QVERIFY(m_vm->editMode());
        QVERIFY(m_commands->isChecked("layout.edit"));
        m_commands->trigger("layout.grid");
        QVERIFY(m_vm->templateMenuOpen());
        m_vm->setTemplateMenuOpen(false);
        m_commands->trigger("layout.saveAs");
        QCOMPARE(m_vm->nameDialog(), QStringLiteral("saveAs"));
        QCOMPARE(m_vm->nameDialogInitial(), QStringLiteral("Default copy"));
        m_vm->closeNameDialog();
        place("a");
        QVERIFY(m_vm->dirty());
        m_commands->trigger("layout.save");
        QVERIFY(!m_vm->dirty());
    }

    void templatesThatDropCamerasSayHowMany() {
        QSignalSpy toast(m_toasts, &ToastHub::toast);
        place("a");
        place("b");
        m_vm->save();
        m_vm->applyTemplate("1");
        QCOMPARE(toast.count(), 1);
        QCOMPARE(toast.first().first().toString(),
                 QStringLiteral("1 camera(s) didn't fit and left the layout. Revert brings them back."));
        m_vm->revert();
        QCOMPARE(m_layout->rowCount(), 2);
    }

    void profilesAreGroupedAndNumbered() {
        QVERIFY(m_vm->createProfile("Night watch"));
        const QString night = m_layout->activeProfileId();
        QVERIFY(m_vm->createProfile("Control room"));
        m_layout->assignProfileToSite(m_layout->activeProfileId(), "other-site");
        QCOMPARE(sections(), (QStringList{"Personal:Default:1", "Personal:Night watch:2",
                                          "Shared with site:Control room:3"}));
        m_commands->trigger("profile.load2");
        QCOMPARE(m_layout->activeProfileId(), night);
        QVERIFY(m_vm->profiles()->rows().at(1).active);
        QVERIFY(!m_commands->isEnabled("profile.load4"));
    }

    void aProfilesMenuActions() {
        const QString first = m_layout->activeProfileId();
        m_vm->duplicate(first);
        QCOMPARE(m_vm->profiles()->rowCount(), 2);
        QCOMPARE(m_vm->profiles()->rows().at(1).name, QStringLiteral("Default copy"));
        m_vm->rename(first, "Lobby");
        QCOMPARE(m_vm->profiles()->rows().at(0).name, QStringLiteral("Lobby"));
        m_layout->assignProfileToSite(first, "other-site");
        m_vm->makePersonal(first);
        QCOMPARE(m_vm->profiles()->rows().at(0).section, QStringLiteral("Personal"));
        m_vm->remove(m_vm->profiles()->rows().at(1).id);
        QCOMPARE(m_vm->profiles()->rowCount(), 1);
    }

    void dialogsCreateRenameDeleteAndShare() {
        m_vm->requestCreate();
        QCOMPARE(m_vm->nameDialogTitle(), QStringLiteral("New profile"));
        QVERIFY(!m_vm->submitName("  "));
        QCOMPARE(m_vm->nameDialog(), QStringLiteral("create"));
        QVERIFY(m_vm->submitName("Gate"));
        QVERIFY(m_vm->nameDialog().isEmpty());
        QCOMPARE(m_vm->profileName(), QStringLiteral("Gate"));
        const QString gate = m_layout->activeProfileId();
        m_vm->requestRename(gate);
        QCOMPARE(m_vm->nameDialogInitial(), QStringLiteral("Gate"));
        QVERIFY(m_vm->submitName("Gate 2"));
        QCOMPARE(m_vm->profileName(), QStringLiteral("Gate 2"));
        m_vm->requestShare(gate);
        m_vm->shareWith("other-site");
        QVERIFY(m_vm->shareProfileId().isEmpty());
        QVERIFY(m_layout->isSharedProfile(gate));
        m_vm->requestDelete(gate);
        QCOMPARE(m_vm->deleteMessage(), QStringLiteral("Delete \"Gate 2\"? Its tiles go with it."));
        m_vm->confirmDelete();
        QCOMPARE(m_vm->profiles()->rowCount(), 1);
    }

    void saveAsMakesANewProfile() {
        place("a");
        QVERIFY(m_vm->saveAs("Entrances"));
        QCOMPARE(m_vm->profileName(), QStringLiteral("Entrances"));
        QVERIFY(!m_vm->dirty());
        QCOMPARE(m_vm->profiles()->rowCount(), 2);
    }
};

QTEST_GUILESS_MAIN(TestLiveLayoutViewModel)
#include "tst_LiveLayoutViewModel.moc"
