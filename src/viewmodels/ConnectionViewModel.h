// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

class AppDatabase;
class CoordinatorManager;
class SiteManager;

// How this app reaches its sites, never mixed: directly (each site added by
// address with its own sign-in) or through one Coordinator deployment. With
// neither yet, the mode is "none". Switching asks first and says what goes
// from this app; nothing is deleted on any server. Also adding an endpoint
// of the held deployment.
class ConnectionViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Connection)
    QML_SINGLETON
    // "none", "direct" or "coordinator".
    Q_PROPERTY(QString mode READ mode NOTIFY modeChanged)
    // The Coordinator's address as the UI names it.
    Q_PROPERTY(QString coordinatorName READ coordinatorName NOTIFY modeChanged)

    // Which add dialog should show: "site", "coordinator" or "".
    Q_PROPERTY(QString pendingAdd READ pendingAdd NOTIFY pendingAddChanged)
    // The Sites area section that holds that dialog.
    Q_PROPERTY(QString pendingSection READ pendingSection NOTIFY pendingAddChanged)

    // The switch confirm: what it says and what goes.
    Q_PROPERTY(bool confirmOpen READ confirmOpen NOTIFY confirmChanged)
    Q_PROPERTY(QString confirmTitle READ confirmTitle NOTIFY confirmChanged)
    Q_PROPERTY(QString confirmText READ confirmText NOTIFY confirmChanged)

    // Adding an endpoint of the held deployment.
    Q_PROPERTY(bool endpointDialogOpen READ endpointDialogOpen NOTIFY endpointChanged)
    Q_PROPERTY(bool endpointChecking READ endpointChecking NOTIFY endpointChanged)
    Q_PROPERTY(QString endpointNotice READ endpointNotice NOTIFY endpointChanged)

    // "Sign out on all devices": its confirm, the request in flight, and
    // why it failed.
    Q_PROPERTY(bool signOutAllOpen READ signOutAllOpen NOTIFY signOutAllChanged)
    Q_PROPERTY(bool signOutAllBusy READ signOutAllBusy NOTIFY signOutAllChanged)
    Q_PROPERTY(QString signOutAllNotice READ signOutAllNotice NOTIFY signOutAllChanged)
    Q_PROPERTY(QString signOutAllText READ signOutAllText NOTIFY signOutAllChanged)

  public:
    static ConnectionViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<ConnectionViewModel>::get();
    }

    ConnectionViewModel(AppDatabase* db, SiteManager* sites, CoordinatorManager* coordinators,
                        QObject* parent = nullptr);

    QString mode() const;
    QString coordinatorName() const;
    QString pendingAdd() const { return m_pendingAdd; }
    QString pendingSection() const {
        return m_pendingAdd == QLatin1String("coordinator") ? QStringLiteral("coordinators")
                                                             : QStringLiteral("sites");
    }
    bool confirmOpen() const { return !m_confirmAction.isEmpty(); }
    QString confirmTitle() const;
    QString confirmText() const;
    bool endpointDialogOpen() const { return m_endpointDialogOpen; }
    bool endpointChecking() const { return m_endpointChecking; }
    QString endpointNotice() const { return m_endpointNotice; }
    bool signOutAllOpen() const { return m_signOutAllOpen; }
    bool signOutAllBusy() const { return m_signOutAllBusy; }
    QString signOutAllNotice() const { return m_signOutAllNotice; }
    QString signOutAllText() const;

    // Add Site in direct mode or with no mode yet. In Coordinator mode a
    // site is registered on the Coordinator instead (Sites view model).
    Q_INVOKABLE void requestAddSite();
    // With no mode yet, opens Add Coordinator. In direct mode it first asks
    // to remove the direct sites. In Coordinator mode it adds an endpoint.
    Q_INVOKABLE void requestAddCoordinator();
    Q_INVOKABLE void requestSwitchToDirect();
    Q_INVOKABLE void requestChangeCoordinator();
    Q_INVOKABLE void confirmSwitch();
    Q_INVOKABLE void cancelSwitch();
    Q_INVOKABLE void clearPendingAdd();
    // Starts Coordinator mode at url. Refused while direct sites exist (it
    // asks to remove them) or while a Coordinator is held.
    Q_INVOKABLE bool addCoordinator(const QString& url);

    Q_INVOKABLE void openEndpointDialog();
    Q_INVOKABLE void closeEndpointDialog();
    Q_INVOKABLE void addEndpoint(const QString& url);
    Q_INVOKABLE void removeEndpoint(const QString& url);

    // Asks first; confirming calls the Coordinator's POST /logout, which ends
    // every session of the user, on this and every other device.
    Q_INVOKABLE void requestSignOutAllDevices();
    Q_INVOKABLE void confirmSignOutAllDevices();
    Q_INVOKABLE void cancelSignOutAllDevices();

  signals:
    void modeChanged();
    void pendingAddChanged();
    void confirmChanged();
    void endpointChanged();
    void signOutAllChanged();

  private:
    void setPendingAdd(const QString& what);
    void askToConfirm(const QString& action);

    AppDatabase* m_db;
    SiteManager* m_sites;
    CoordinatorManager* m_coordinators;
    QString m_pendingAdd;
    // "toDirect", "toCoordinator" or "changeCoordinator" while asking.
    QString m_confirmAction;
    bool m_endpointDialogOpen = false;
    bool m_endpointChecking = false;
    QString m_endpointUrl;
    QString m_endpointNotice;
    bool m_signOutAllOpen = false;
    bool m_signOutAllBusy = false;
    QString m_signOutAllNotice;
};
