// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QAbstractListModel>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

class BackendClient;
class CameraModel;
class SiteManager;

// The Add cameras dialog: ONVIF cameras the server finds on its network,
// to tick and add with one login, or one camera typed in by hand. Adding
// asks the server for each camera's stream addresses, then creates it.
class CameraDiscoveryViewModel : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(CameraDiscovery)
    // 0 found on the network, 1 added by hand.
    Q_PROPERTY(int mode READ mode WRITE setMode NOTIFY stateChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY stateChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QString foundText READ foundText NOTIFY stateChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY stateChanged)
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY stateChanged)
    Q_PROPERTY(int checkedCount READ checkedCount NOTIFY stateChanged)
    Q_PROPERTY(QString addText READ addText NOTIFY stateChanged)
    Q_PROPERTY(bool canAdd READ canAdd NOTIFY stateChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)
    Q_PROPERTY(QString manualName READ manualName WRITE setManualName NOTIFY stateChanged)
    Q_PROPERTY(QString manualUrl READ manualUrl WRITE setManualUrl NOTIFY stateChanged)
    Q_PROPERTY(QString manualSubUrl READ manualSubUrl WRITE setManualSubUrl NOTIFY stateChanged)
    Q_PROPERTY(QString manualUrlError READ manualUrlError NOTIFY stateChanged)

  public:
    enum Roles { NameRole = Qt::UserRole + 1, HostRole, CheckedRole, CheckableRole, StateTextRole, StateToneRole };

    explicit CameraDiscoveryViewModel(QObject* parent = nullptr);
    void setServices(SiteManager* sites, CameraModel* cameras);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int mode() const { return m_mode; }
    void setMode(int mode);
    bool scanning() const { return m_scanning; }
    bool busy() const { return m_scanning || m_adding; }
    QString foundText() const;
    QString username() const { return m_username; }
    void setUsername(const QString& v);
    QString password() const { return m_password; }
    void setPassword(const QString& v);
    int checkedCount() const;
    QString addText() const;
    bool canAdd() const;
    QString errorText() const { return m_error; }
    QString manualName() const { return m_manualName; }
    void setManualName(const QString& v);
    QString manualUrl() const { return m_manualUrl; }
    void setManualUrl(const QString& v);
    QString manualSubUrl() const { return m_manualSubUrl; }
    void setManualSubUrl(const QString& v);
    QString manualUrlError() const;

    // Starts again: clears the form and scans the network.
    Q_INVOKABLE void start();
    Q_INVOKABLE void scan();
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE void add();

  signals:
    void stateChanged();
    // Everything asked for was added; the dialog closes.
    void finished(const QString& message);

  private:
    struct Device {
        QString xaddr, name, host, existing;
        bool checked = false;
        QString state; // ready, added, adding, done, failed
        QString error;
    };
    BackendClient* client() const;
    void addNext();
    void createCamera(int row, const QString& name, const QString& main, const QString& sub);
    void finishAdding();
    void changed(int row);
    QString existingCameraAt(const QString& host) const;

    QPointer<SiteManager> m_sites;
    QPointer<CameraModel> m_cameras;
    QList<Device> m_devices;
    int m_mode = 0;
    bool m_scanning = false;
    bool m_adding = false;
    int m_added = 0;
    QString m_username;
    QString m_password;
    QString m_error;
    QString m_manualName, m_manualUrl, m_manualSubUrl;
};
