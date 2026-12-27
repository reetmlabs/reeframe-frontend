// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QAbstractListModel>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class AppDatabase;
class SiteManager;

// Clip exports of this session: each asks the server to cut the clip, waits
// for it, and saves the file in the exports folder. The Jobs popup lists
// them; Search and Events add to them.
class ExportJobs : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(Jobs)
    QML_SINGLETON
    Q_PROPERTY(int runningCount READ runningCount NOTIFY summaryChanged)
    // "2 exports running", or "" when none runs.
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY summaryChanged)
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY summaryChanged)

  public:
    static ExportJobs* create(QQmlEngine*, QJSEngine*) { return QmlInstance<ExportJobs>::get(); }

    enum Roles { TitleRole = Qt::UserRole + 1, DetailRole, StateRole, PathRole };

    ExportJobs(SiteManager* sites, AppDatabase* db, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int runningCount() const;
    QString summaryText() const;
    QString folder() const { return m_folder; }
    void setFolder(const QString& folder);

    // from and to are milliseconds since the epoch.
    Q_INVOKABLE void add(const QString& cameraId, const QString& cameraName, qint64 from, qint64 to);
    Q_INVOKABLE void openFolder(int row) const;
    // Stops following the job and takes it off the list.
    Q_INVOKABLE void remove(int row);

    void setPollIntervalForTest(int ms) { m_poll.setInterval(ms); }

  signals:
    void summaryChanged();
    void folderChanged();
    // A clip was saved, or failed: for a toast.
    void finished(const QString& message);

  private:
    struct Job {
        QString id, cameraId, title, state, error, path, url;
        qint64 from = 0;
    };
    void pollAll();
    void download(int row);
    void setState(int row, const QString& state, const QString& error = {});
    int rowOf(const QString& id) const;

    QPointer<SiteManager> m_sites;
    AppDatabase* m_db;
    QList<Job> m_jobs;
    QString m_folder;
    QTimer m_poll;
    QNetworkAccessManager m_nam;
};
