// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "CommandCatalog.h"
#include "CommandRegistry.h"
#include "LiveLayoutViewModel.h"
#include "MatrixWindows.h"
#include "TileLayoutModel.h"

#include <QGuiApplication>
#include <QScreen>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QUuid>
#include <QWindow>

// The matrices of a profile and their windows: extra matrices, where each
// window goes and comes back, the four-window limit, docking, closing,
// Remove matrix, the unsaved prompt and which matrix the keys reach.
class TestMatrixWindows : public QObject {
    Q_OBJECT

    AppDatabase* m_db = nullptr;
    TileLayoutModel* m_layout = nullptr;
    CommandRegistry* m_commands = nullptr;
    MatrixWindows* m_windows = nullptr;
    QList<QWindow*> m_made;

    // What QML does for each row: a window handed to its matrix.
    QWindow* windowFor(MatrixEntry* entry) {
        auto* w = new QWindow;
        w->resize(640, 360);
        m_made.append(w);
        entry->attachWindow(w);
        return w;
    }
    MatrixEntry* row(int i) const {
        return m_windows->data(m_windows->index(i), MatrixWindows::MatrixRole).value<MatrixEntry*>();
    }
    // The windows come back as a restart would bring them.
    void restart() {
        const QString profile = m_layout->activeProfileId();
        const QString site = m_layout->activeSiteId();
        m_layout->setActiveSiteId(QUuid::createUuid().toString());
        m_layout->setActiveSiteId(site);
        m_layout->setActiveProfileId(profile);
    }

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Matrix Windows Tests"));
        m_db = new AppDatabase(this);
        m_layout = new TileLayoutModel(m_db, this);
        m_commands = new CommandRegistry(this);
        addDefaultCommands(m_commands);
        m_commands->setActiveScopes({"live"});
        m_windows = new MatrixWindows(m_db, m_layout, this);
        m_windows->setCommands(m_commands);
    }

    void init() { m_layout->setActiveSiteId(QUuid::createUuid().toString()); }

    void cleanup() {
        qDeleteAll(m_made);
        m_made.clear();
    }

    void theProfilesOwnMatrixComesFirstAndStaysInTheMainWindow() {
        QCOMPARE(m_windows->rowCount(), 1);
        QVERIFY(row(0)->isMain());
        QCOMPARE(m_windows->attached(), row(0));
        QCOMPARE(row(0)->layout(), m_layout);
        QVERIFY(m_windows->note().isEmpty());
        QCOMPARE(m_windows->windowCount(), 0);
        QVERIFY(m_commands->isEnabled("matrix.new"));
    }

    void aNewMatrixFloatsEmptyOnATwoByTwoGrid() {
        const QString id = m_windows->newMatrix();
        QCOMPARE(m_windows->rowCount(), 2);
        MatrixEntry* e = m_windows->entry(id);
        QVERIFY(e->floating());
        QCOMPARE(e->templateText(), QStringLiteral("2×2"));
        QCOMPARE(e->layout()->rowCount(), 4);
        QVERIFY(!e->dirty());
        QVERIFY(e->name().endsWith(", matrix 2"));
        QWindow* w = windowFor(e);
        QVERIFY(w->isVisible());
        QCOMPARE(m_windows->windowCount(), 1);
        // The profile list doesn't show it.
        QCOMPARE(m_layout->profileIds().size(), 1);
    }

    void addCameraFillsTheFirstEmptyTile() {
        MatrixEntry* e = m_windows->entry(m_windows->newMatrix());
        e->addCamera("cam-a");
        e->addCamera("cam-a");
        e->addCamera("cam-b");
        QCOMPARE(e->layout()->rowCount(), 4);
        QVERIFY(e->layout()->hasCameraAssigned("cam-a"));
        QVERIFY(e->layout()->hasCameraAssigned("cam-b"));
        QCOMPARE(e->layout()->assignedCameraIds().size(), 2);
        QVERIFY(e->dirty());
        QVERIFY(m_windows->dirty());
        e->save();
        QVERIFY(!m_windows->dirty());
    }

    void aWindowComesBackWhereItWas() {
        const QString id = m_windows->newMatrix();
        QWindow* w = windowFor(m_windows->entry(id));
        const QRect area = QGuiApplication::primaryScreen()->availableGeometry();
        const QRect place(area.x() + 40, area.y() + 30, 500, 300);
        w->setGeometry(place);
        QTRY_COMPARE(m_db->loadProfileMatrices(m_layout->activeProfileId()).last().geometry, place);
        QCOMPARE(m_db->loadProfileMatrices(m_layout->activeProfileId()).last().screen,
                 QGuiApplication::primaryScreen()->name());

        restart();
        QCOMPARE(m_windows->rowCount(), 2);
        MatrixEntry* back = m_windows->entry(id);
        QVERIFY(back->floating());
        QWindow* again = windowFor(back);
        QCOMPARE(again->geometry(), place);
    }

    void aMissingScreenFallsBackToTheMainScreen() {
        const QString id = m_windows->newMatrix();
        ProfileMatrixRecord r = m_db->loadProfileMatrices(m_layout->activeProfileId()).last();
        QCOMPARE(r.matrixId, id);
        r.geometry = QRect(5000, 4000, 500, 300);
        r.screen = QStringLiteral("no-such-screen");
        m_db->saveProfileMatrix(r);
        restart();
        QWindow* w = windowFor(m_windows->entry(id));
        const QRect area = QGuiApplication::primaryScreen()->availableGeometry();
        QCOMPARE(w->screen(), QGuiApplication::primaryScreen());
        QVERIFY(area.contains(w->geometry().center()));
        QCOMPARE(w->size(), QSize(500, 300));
    }

    void atMostFourWindowsFloat() {
        for (int i = 0; i < 4; ++i)
            QVERIFY(!m_windows->newMatrix().isEmpty());
        QCOMPARE(m_windows->windowCount(), 4);
        QVERIFY(!m_windows->canOpenWindow());
        QVERIFY(m_windows->newMatrix().isEmpty());
        QVERIFY(!m_commands->isEnabled("matrix.new"));
        QCOMPARE(m_commands->disabledReason("matrix.new"), m_windows->limitText());
        // The profile's own matrix can't float either, and cameras can't open.
        m_windows->setFloating(m_windows->mainMatrix(), true);
        QVERIFY(!m_windows->mainMatrix()->floating());
        m_windows->openCamera({{"cameraId", "cam-a"}, {"cameraName", "Gate"}});
        QCOMPARE(m_windows->cameraWindows()->rowCount(), 0);
    }

    void cameraWindowsCountTowardsTheLimitAndAreNotKept() {
        m_windows->openCamera({{"cameraId", "cam-a"}, {"cameraName", "Gate"}, {"subRestreamUrl", "rtsp://s"}});
        auto* cams = m_windows->cameraWindows();
        QCOMPARE(cams->rowCount(), 1);
        QCOMPARE(cams->data(cams->index(0), CameraWindowList::RestreamUrlRole).toString(), QStringLiteral("rtsp://s"));
        QCOMPARE(m_windows->windowCount(), 1);
        QVERIFY(m_db->loadProfileMatrices(m_layout->activeProfileId()).isEmpty());
        cams->close(cams->data(cams->index(0), CameraWindowList::WindowIdRole).toInt());
        QTRY_COMPARE(cams->rowCount(), 0);
    }

    void dockingSwapsWithTheMatrixInTheMainWindow() {
        const QString id = m_windows->newMatrix();
        MatrixEntry* extra = m_windows->entry(id);
        MatrixEntry* own = m_windows->mainMatrix();
        QWindow* ownWindow = windowFor(own);
        windowFor(extra);
        extra->dock();
        QCOMPARE(m_windows->attached(), extra);
        QVERIFY(own->floating());
        QVERIFY(ownWindow->isVisible());
        QCOMPARE(m_windows->windowCount(), 1);
        // Kept for the next start.
        restart();
        QCOMPARE(m_windows->attached(), m_windows->entry(id));
        QVERIFY(m_windows->mainMatrix()->floating());
        // Everything floating: the main window says where they went.
        m_windows->setFloating(m_windows->entry(id), true);
        QVERIFY(!m_windows->attached());
        QVERIFY(m_windows->note().contains("2 windows"));
    }

    void closingAnExtraMatrixParksIt() {
        MatrixEntry* own = m_windows->mainMatrix();
        MatrixEntry* e = m_windows->entry(m_windows->newMatrix());
        QWindow* w = windowFor(e);
        e->addCamera("cam-a");
        w->close();
        // Nothing asked and nothing lost: it stays in the profile, hidden.
        QCOMPARE(m_windows->rowCount(), 2);
        QVERIFY(e->parked());
        QVERIFY(!w->isVisible());
        QCOMPARE(m_windows->attached(), own);
        QCOMPARE(m_windows->windowCount(), 0);
        QCOMPARE(e->placeText(), QStringLiteral("Closed"));
        QCOMPARE(e->cameraCount(), 1);
        // Kept for the next start.
        restart();
        e = row(1);
        QVERIFY(e->parked());
        // The Matrices list opens it where it was.
        w = windowFor(e);
        QVERIFY(!w->isVisible());
        m_windows->setListOpen(true);
        m_windows->openFromList(e);
        QVERIFY(!m_windows->listOpen());
        QVERIFY(!e->parked());
        QVERIFY(w->isVisible());
        QCOMPARE(m_windows->windowCount(), 1);
    }

    void aParkedMatrixOpensOnlyUnderTheLimit() {
        MatrixEntry* e = m_windows->entry(m_windows->newMatrix());
        windowFor(e)->close();
        QVERIFY(e->parked());
        for (int i = 0; i < 4; ++i)
            m_windows->newMatrix();
        QCOMPARE(m_windows->windowCount(), 4);
        e->open();
        QVERIFY(e->parked());
    }

    void closingTheOwnMatrixParksItWhileAnotherIsInTheMainWindow() {
        MatrixEntry* own = m_windows->mainMatrix();
        MatrixEntry* e = m_windows->entry(m_windows->newMatrix());
        windowFor(e);
        QWindow* w = windowFor(own);
        e->dock();
        QCOMPARE(m_windows->attached(), e);
        QVERIFY(w->isVisible());
        w->close();
        QVERIFY(own->parked());
        QCOMPARE(m_windows->attached(), e);
        // Docking it from closed swaps the other into a window.
        own->dock();
        QCOMPARE(m_windows->attached(), own);
        QVERIFY(e->shown());
    }

    void removeMatrixAsksOnlyWhenItHasCameras() {
        MatrixEntry* empty = m_windows->entry(m_windows->newMatrix());
        empty->remove();
        QVERIFY(!empty->removeAsked());
        QTRY_COMPARE(m_windows->rowCount(), 1);

        MatrixEntry* e = m_windows->entry(m_windows->newMatrix());
        e->addCamera("cam-a");
        e->remove();
        QVERIFY(e->removeAsked());
        QVERIFY(e->removeQuestion().contains("1 camera"));
        e->answerRemove(false);
        QVERIFY(!e->removeAsked());
        QCOMPARE(m_windows->rowCount(), 2);
        e->remove();
        e->answerRemove(true);
        QTRY_COMPARE(m_windows->rowCount(), 1);
        QVERIFY(m_layout->extraMatrixIds(m_layout->activeProfileId()).isEmpty());
    }

    void theProfilesOwnMatrixCantBeRemoved() {
        MatrixEntry* own = m_windows->mainMatrix();
        m_layout->assignCamera(m_layout->addTile(), "cam-a");
        own->remove();
        QVERIFY(!own->removeAsked());
        QTest::qWait(10);
        QCOMPARE(m_windows->rowCount(), 1);
    }

    void switchingProfilesWithUnsavedChangesAsksFirst() {
        const QString first = m_layout->activeProfileId();
        const QString second = m_layout->createProfile("Second");
        LiveLayoutViewModel live(m_layout, m_commands, nullptr);
        live.setWindows(m_windows);
        m_layout->assignCamera(m_layout->addTile(), "cam-a");

        live.load(second);
        QVERIFY(m_windows->leaveAsked());
        QVERIFY(m_windows->leaveQuestion().contains("Second"));
        QCOMPARE(m_layout->activeProfileId(), first);
        m_windows->answerLeave("cancel");
        QVERIFY(!m_windows->leaveAsked());
        QCOMPARE(m_layout->activeProfileId(), first);

        live.load(second);
        m_windows->answerLeave("save");
        QCOMPARE(m_layout->activeProfileId(), second);
        QVERIFY(!m_layout->profileDirty(first));

        // Don't save puts the profile back to its last Save.
        m_layout->assignCamera(m_layout->addTile(), "cam-b");
        live.load(first);
        m_windows->answerLeave("discard");
        QCOMPARE(m_layout->activeProfileId(), first);
        QVERIFY(!m_layout->profileDirty(second));
        // Saved: nothing to ask.
        live.load(second);
        QVERIFY(!m_windows->leaveAsked());
        QCOMPARE(m_layout->activeProfileId(), second);
    }

    void quittingWithUnsavedChangesAsksFirst() {
        QVERIFY(m_windows->requestQuit());
        m_layout->assignCamera(m_layout->addTile(), "cam-a");
        QVERIFY(!m_windows->requestQuit());
        QVERIFY(m_windows->leaveAsked());
        QVERIFY(m_windows->leaveQuestion().contains("quitting"));
        m_windows->answerLeave("cancel");
        QVERIFY(m_windows->dirty());
    }

    void closingTheProfilesOwnMatrixDocksIt() {
        MatrixEntry* own = m_windows->mainMatrix();
        QWindow* w = windowFor(own);
        m_windows->setFloating(own, true);
        QVERIFY(w->isVisible());
        w->close();
        QVERIFY(!own->floating());
        QVERIFY(!w->isVisible());
        QCOMPARE(m_windows->rowCount(), 1);
    }

    void theFocusedWindowsMatrixGetsTheKeys() {
        MatrixEntry* e = m_windows->entry(m_windows->newMatrix());
        QWindow* w = windowFor(e);
        // Nothing focused, or the main window: the matrix shown there.
        QVERIFY(m_windows->mainMatrix()->active());
        QVERIFY(!e->active());
        w->requestActivate();
        QTRY_VERIFY(e->active());
        QVERIFY(!m_windows->mainMatrix()->active());
        QCOMPARE(m_windows->focusedFloating(), e);
    }

    void saveAsAndSwitchingProfilesBringTheirWindows() {
        const QString first = m_layout->activeProfileId();
        m_windows->newMatrix();
        QCOMPARE(m_windows->rowCount(), 2);
        const QString other = m_layout->createProfile("Other");
        m_layout->setActiveProfileId(other);
        QCOMPARE(m_windows->rowCount(), 1);
        m_layout->setActiveProfileId(first);
        QCOMPARE(m_windows->rowCount(), 2);
        m_layout->saveAs("Copy");
        QCOMPARE(m_windows->rowCount(), 2);
        QVERIFY(m_windows->data(m_windows->index(1), MatrixWindows::MatrixIdRole).toString()
                != m_layout->extraMatrixIds(first).value(0));
    }
};

QTEST_MAIN(TestMatrixWindows)
#include "tst_MatrixWindows.moc"
