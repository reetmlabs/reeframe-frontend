// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "OverlayPrefs.h"
#include "SettingsViewModel.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestSettingsViewModel : public QObject {
    Q_OBJECT

  private slots:
    void initTestCase() { m_db = new AppDatabase(this); }

    void init() {
        m_prefs = new OverlayPrefs(m_db, this);
        m_prefs->setSlotTl(QStringLiteral("timestamp"));
        m_prefs->setCustomBr(QStringLiteral("Lobby"));
        m_prefs->setFontSize(12);
        m_prefs->setTextColor(QStringLiteral("#ffee55"));
        m_prefs->setBgOpacity(0.4);
        m_prefs->setHeaderShowClose(true);
    }

    void cleanup() { delete m_prefs; }

    void settingPrefsLoadsTheDraft() {
        SettingsViewModel vm;
        vm.setPrefs(m_prefs);
        QCOMPARE(vm.property("slotTl").toString(), QStringLiteral("timestamp"));
        QCOMPARE(vm.property("customBr").toString(), QStringLiteral("Lobby"));
        QCOMPARE(vm.property("fontSize").toInt(), 12);
        QCOMPARE(vm.textColor(), QStringLiteral("#ffee55"));
        QCOMPARE(vm.property("bgOpacity").toDouble(), 0.4);
    }

    void editsWaitForApply() {
        SettingsViewModel vm;
        vm.setPrefs(m_prefs);
        vm.setProperty("slotTl", QStringLiteral("custom"));
        vm.setProperty("customTl", QStringLiteral("Gate 3"));
        vm.setProperty("headerShowClose", false);
        vm.setTextColor(QStringLiteral("#44ddff"));
        QCOMPARE(m_prefs->slotTl(), QStringLiteral("timestamp"));
        QCOMPARE(m_prefs->headerShowClose(), true);

        vm.apply();
        QCOMPARE(m_prefs->slotTl(), QStringLiteral("custom"));
        QCOMPARE(m_prefs->customTl(), QStringLiteral("Gate 3"));
        QCOMPARE(m_prefs->headerShowClose(), false);
        QCOMPARE(m_prefs->textColor(), QStringLiteral("#44ddff"));
    }

    void resetDiscardsEdits() {
        SettingsViewModel vm;
        vm.setPrefs(m_prefs);
        QSignalSpy closeSpy(&vm, &SettingsViewModel::headerShowCloseChanged);
        vm.setProperty("headerShowClose", false);
        vm.setProperty("fontSize", 14);

        vm.reset();
        QCOMPARE(vm.property("headerShowClose").toBool(), true);
        QCOMPARE(vm.property("fontSize").toInt(), 12);
        QCOMPARE(closeSpy.count(), 2);
        QCOMPARE(m_prefs->fontSize(), 12);
    }

    void onlyHexColorsAreTaken() {
        SettingsViewModel vm;
        vm.setPrefs(m_prefs);
        QSignalSpy spy(&vm, &SettingsViewModel::textColorChanged);
        vm.setTextColor(QStringLiteral("blue"));
        QCOMPARE(vm.textColor(), QStringLiteral("#ffee55"));
        QCOMPARE(spy.count(), 1);
        vm.setTextColor(QStringLiteral("#abcdef"));
        QCOMPARE(vm.textColor(), QStringLiteral("#abcdef"));
    }

    void theTabIsNotPartOfTheDraft() {
        SettingsViewModel vm;
        vm.setPrefs(m_prefs);
        vm.setProperty("currentTab", 2);
        vm.reset();
        QCOMPARE(vm.property("currentTab").toInt(), 2);
    }

    void withoutPrefsNothingHappens() {
        SettingsViewModel vm;
        vm.setProperty("fontSize", 14);
        vm.apply();
        vm.reset();
        QCOMPARE(vm.property("fontSize").toInt(), 14);
    }

  private:
    AppDatabase* m_db = nullptr;
    OverlayPrefs* m_prefs = nullptr;
};

int main(int argc, char** argv) {
    // The app database goes to a directory that is removed afterwards.
    QTemporaryDir data;
    qputenv("XDG_DATA_HOME", data.path().toUtf8());
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Unit Tests"));
    TestSettingsViewModel test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_SettingsViewModel.moc"
