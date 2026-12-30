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
class CommandRegistry;
class SiteManager;

// Clip exports of this session: each asks the server to cut the clip, waits
// for it, and saves the file in the exports folder. The Jobs popup lists
// them; Search, Events and the Recordings panel add to them.
class ExportJobs : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(Jobs)
    QML_SINGLETON
    Q_PROPERTY(int runningCount READ runningCount NOTIFY summaryChanged)
    // "2 exports running", or "" when none runs.
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY summaryChanged)
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY summaryChanged)
    // For the status bar while the list isn't empty: "1 export running",
    // else "2 exports saved" or "1 export failed".
    Q_PROPERTY(QString statusText READ statusText NOTIFY summaryChanged)
    // The Jobs popup over the status bar ("jobs.open" toggles it).
    Q_PROPERTY(bool popupOpen READ popupOpen WRITE setPopupOpen NOTIFY popupOpenChanged)

  public:
    static ExportJobs* create(QQmlEngine*, QJSEngine*) { return QmlInstance<ExportJobs>::get(); }

    enum Roles { TitleRole = Qt::UserRole + 1, DetailRole, StateRole, PathRole };

    ExportJobs(SiteManager* sites, AppDatabase* db, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int runningCount() const;
    QString summaryText() const;
    QString statusText() const;
    bool popupOpen() const { return m_popupOpen; }
    void setPopupOpen(bool open);
    void setCommands(CommandRegistry* commands);
    // Takes every finished job off the list.
    Q_INVOKABLE void clearFinished();
    QString folder() const { return m_folder; }
    void setFolder(const QString& folder);

    // from and to are milliseconds since the epoch.
    Q_INVOKABLE void add(const QString& cameraId, const QString& cameraName, qint64 from, qint64 to);
    // The same with ISO 8601 instants; an empty end means now.
    Q_INVOKABLE void addRange(const QString& cameraId, const QString& cameraName, const QString& fromIso,
                              const QString& toIso);
    // "40 s", "12 min" or "2 h 5 min".
    static QString durationText(qint64 ms);
    Q_INVOKABLE void openFolder(int row) const;
    // Stops following the job and takes it off the list.
    Q_INVOKABLE void remove(int row);

    void setPollIntervalForTest(int ms) { m_poll.setInterval(ms); }

  signals:
    void summaryChanged();
    void folderChanged();
    void popupOpenChanged();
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
    bool m_popupOpen = false;
    QTimer m_poll;
    QNetworkAccessManager m_nam;
};
