// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include "CameraDiscoveryViewModel.h"
#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

class BackendClient;
class CameraModel;
class ConnectionViewModel;
class CoordinatorManager;
class ShellViewModel;
class SiteManager;
class TileLayoutModel;

// First run, in Live's work area while there is no site: connect to a
// server (or a Coordinator), sign in (which creates the admin on a new
// server), add cameras, and open a first layout with them. Every step can
// be skipped.
class FirstRunViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(FirstRun)
    QML_SINGLETON
    Q_PROPERTY(bool active READ active NOTIFY changed)
    // 0 connect, 1 account, 2 cameras, 3 done
    Q_PROPERTY(int step READ step NOTIFY changed)
    Q_PROPERTY(QStringList steps READ steps CONSTANT)
    Q_PROPERTY(QString connectMode READ connectMode WRITE setConnectMode NOTIFY changed)
    Q_PROPERTY(QString serverUrl READ serverUrl WRITE setServerUrl NOTIFY changed)
    Q_PROPERTY(QString coordinatorUrl READ coordinatorUrl WRITE setCoordinatorUrl NOTIFY changed)
    Q_PROPERTY(QString testText READ testText NOTIFY changed)
    Q_PROPERTY(QString testTone READ testTone NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString errorText READ errorText NOTIFY changed)
    Q_PROPERTY(bool canContinue READ canContinue NOTIFY changed)
    Q_PROPERTY(QString continueText READ continueText NOTIFY changed)
    Q_PROPERTY(QString siteName READ siteName NOTIFY changed)
    Q_PROPERTY(CameraDiscoveryViewModel* discovery READ discovery CONSTANT)
    Q_PROPERTY(QString doneText READ doneText NOTIFY changed)
    // The tested server's certificate fingerprint while it isn't trusted
    // yet, else "". trustServer() trusts it and goes on.
    Q_PROPERTY(QString fingerprint READ fingerprint NOTIFY changed)
    Q_PROPERTY(QString fingerprintText READ fingerprintText CONSTANT)
    // The server asked for its setup token to create the first user.
    Q_PROPERTY(bool needsSetupToken READ needsSetupToken NOTIFY changed)
    Q_PROPERTY(QString setupTokenText READ setupTokenText CONSTANT)

  public:
    static FirstRunViewModel* create(QQmlEngine*, QJSEngine*) { return QmlInstance<FirstRunViewModel>::get(); }

    FirstRunViewModel(SiteManager* sites, CoordinatorManager* coordinators, QObject* parent = nullptr);

    bool active() const { return m_running; }
    int step() const { return m_step; }
    QStringList steps() const;
    QString connectMode() const { return m_connectMode; }
    void setConnectMode(const QString& mode);
    QString serverUrl() const { return m_serverUrl; }
    void setServerUrl(const QString& url);
    QString coordinatorUrl() const { return m_coordinatorUrl; }
    void setCoordinatorUrl(const QString& url);
    QString testText() const { return m_testText; }
    QString testTone() const { return m_testTone; }
    bool busy() const { return m_busy; }
    QString errorText() const { return m_error; }
    bool canContinue() const;
    QString continueText() const;
    QString siteName() const;
    CameraDiscoveryViewModel* discovery() { return &m_discovery; }
    QString doneText() const;
    QString fingerprint() const;
    QString fingerprintText() const;
    bool needsSetupToken() const;
    QString setupTokenText() const;

    // Starts again from Connect while there is no site.
    Q_INVOKABLE void start();
    Q_INVOKABLE void test();
    Q_INVOKABLE void next();
    Q_INVOKABLE void back();
    Q_INVOKABLE void skip();
    Q_INVOKABLE void signIn(const QString& username, const QString& password,
                            const QString& setupToken = {});
    Q_INVOKABLE void trustServer();

  signals:
    void changed();

  private:
    BackendClient* client() const;
    void setStep(int step);
    void connectServer();
    void buildLayout();
    void finish();
    static QString normalised(const QString& url);

    QPointer<SiteManager> m_sites;
    QPointer<CoordinatorManager> m_coordinators;
    CameraDiscoveryViewModel m_discovery;
    bool m_running = false;
    int m_step = 0;
    QString m_connectMode = QStringLiteral("server");
    QString m_serverUrl;
    QString m_coordinatorUrl;
    QString m_testText;
    QString m_testTone;
    QString m_testedUrl;
    bool m_testOk = false;
    bool m_continueAfterTest = false;
    bool m_busy = false;
    bool m_adding = false; // this site's own addSite() is running
    QString m_error;
    QString m_siteId;
    int m_addedCameras = 0;
};
