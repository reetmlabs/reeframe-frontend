// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QAbstractListModel>
#include <QMetaObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

class SiteManager;

// Every site of this app for the account chip: which ones are signed in,
// as whom, and which are still missing a sign-in.
class AccountSitesViewModel : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(AccountSites)
    QML_SINGLETON
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    // "Signed in to 2 of 3 sites".
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY stateChanged)
    Q_PROPERTY(int missingCount READ missingCount NOTIFY stateChanged)

  public:
    static AccountSitesViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<AccountSitesViewModel>::get();
    }

    enum Role {
        SiteIdRole = Qt::UserRole + 1,
        SiteNameRole,
        SiteSignedInRole,
        // "Signed in as ana", "Not signed in" or "Offline".
        SiteStateTextRole,
        SiteActiveRole,
    };
    Q_ENUM(Role)

    explicit AccountSitesViewModel(SiteManager* sites, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString summaryText() const;
    int missingCount() const;

  signals:
    void countChanged();
    void stateChanged();

  private:
    void rebuild();
    void changed();
    bool signedIn(int row) const;

    QPointer<SiteManager> m_sites;
    QList<QMetaObject::Connection> m_clientConnections;
};
