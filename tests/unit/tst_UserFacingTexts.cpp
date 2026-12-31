// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "BackendClient.h"
#include "UsersViewModel.h"

#include <QTest>
#include <QTranslator>

// Texts the app shows for what the backend sends: permission ids in the role
// list and the command that prints the server's fingerprint.
class TestUserFacingTexts : public QObject {
    Q_OBJECT

    // Every permission id the backend's roles can hold (vms-core rbac.rs).
    const QStringList m_permissions{
        "cameras.read",       "cameras.write",   "live.view",          "recordings.read",
        "recordings.export",  "events.read",     "events.acknowledge", "pipelines.read",
        "pipelines.write",    "pipelines.run",   "sources.read",       "sources.write",
        "destinations.read",  "destinations.write", "contacts.read",   "contacts.write",
        "layouts.read",       "layouts.write",   "settings.read",      "settings.write",
        "users.read",         "users.manage",    "audit.read",         "health.read",
        "ptz.control",        "talk"};

  private slots:
    void everyPermissionHasAText() {
        for (const QString& p : m_permissions)
            QVERIFY2(UsersViewModel::permissionText(p) != p, qPrintable(p));
    }

    void featuresTheAppLacksAreNotDescribedAsWorking() {
        QCOMPARE(UsersViewModel::permissionText("ptz.control"), "PTZ control (not in this app yet)");
        QCOMPARE(UsersViewModel::permissionText("talk"), "Talk through cameras (not in this app yet)");
    }

    void everyPermissionIsTranslatedToGerman() {
        QTranslator de;
        QVERIFY(de.load(QStringLiteral(REEFRAME_QM_DIR "/reeframe-fe_de.qm")));
        for (const QString& p : m_permissions) {
            const QString english = UsersViewModel::permissionText(p);
            QVERIFY2(!de.translate("UsersViewModel", english.toUtf8()).isEmpty(), qPrintable(english));
        }
        QCoreApplication::installTranslator(&de);
        QCOMPARE(UsersViewModel::permissionText("talk"), "Über Kameras sprechen (noch nicht in dieser App)");
        QCoreApplication::removeTranslator(&de);
    }

    void fingerprintCommandIsTheOneThePackagesShip() {
        const QString text = BackendClient::unknownServerText();
        QVERIFY(!text.contains("reeframe-backend"));
        QVERIFY(text.contains("sudo -u reeframe sh -c 'cd /var/lib/reeframe && vms-daemon fingerprint'"));
        QVERIFY(text.contains("docker exec reeframe vms-daemon fingerprint"));
    }
};

QTEST_GUILESS_MAIN(TestUserFacingTexts)
#include "tst_UserFacingTexts.moc"
