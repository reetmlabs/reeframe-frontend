// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include "UsersViewModel.h" // MapRows
#include <QElapsedTimer>
#include <QJsonObject>
#include <QPointer>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class BackendClient;
class ShellViewModel;
class SiteManager;

// System health of the active site: status cards from GET /system/health,
// polled every 10 s while the area is open (each card's line is the values
// seen since then); the site's server; this app's own load; and the server
// log, which can follow new lines.
class HealthViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Health)
    QML_SINGLETON
    Q_PROPERTY(QString section READ section NOTIFY sectionChanged)
    Q_PROPERTY(QVariantList sections READ sections CONSTANT)
    Q_PROPERTY(QString statusText READ statusText NOTIFY healthChanged)
    Q_PROPERTY(QString statusTone READ statusTone NOTIFY healthChanged)
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY healthChanged)
    // [{cardId, title, icon, value, detail, tone, points}]
    Q_PROPERTY(QVariantList cards READ cards NOTIFY healthChanged)
    Q_PROPERTY(QVariantList serverCards READ serverCards NOTIFY healthChanged)
    Q_PROPERTY(QVariantList appCards READ appCards NOTIFY healthChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY healthChanged)
    Q_PROPERTY(QString currentCard READ currentCard WRITE setCurrentCard NOTIFY currentChanged)
    // The inspector: {title, subtitle, rows: [{label, value, tone}], advice}
    Q_PROPERTY(QVariantMap detail READ detail NOTIFY currentChanged)

    Q_PROPERTY(MapRows* logs READ logs CONSTANT)
    Q_PROPERTY(QString logLevel READ logLevel WRITE setLogLevel NOTIFY logsChanged)
    Q_PROPERTY(QString logQuery READ logQuery WRITE setLogQuery NOTIFY logsChanged)
    Q_PROPERTY(bool follow READ follow WRITE setFollow NOTIFY logsChanged)
    Q_PROPERTY(QString logEmptyText READ logEmptyText NOTIFY logsChanged)

  public:
    static HealthViewModel* create(QQmlEngine*, QJSEngine*) { return QmlInstance<HealthViewModel>::get(); }

    HealthViewModel(SiteManager* sites, ShellViewModel* shell, QObject* parent = nullptr);

    QString section() const;
    QVariantList sections() const;
    QString statusText() const;
    QString statusTone() const;
    QString summaryText() const;
    QVariantList cards() const;
    QVariantList serverCards() const;
    QVariantList appCards() const;
    QString errorText() const { return m_error; }
    QString currentCard() const { return m_currentCard; }
    void setCurrentCard(const QString& id);
    QVariantMap detail() const;

    MapRows* logs() { return &m_logRows; }
    QString logLevel() const { return m_logLevel; }
    void setLogLevel(const QString& level);
    QString logQuery() const { return m_logQuery; }
    void setLogQuery(const QString& query);
    bool follow() const { return m_follow; }
    void setFollow(bool follow);
    QString logEmptyText() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void reloadLogs();
    Q_INVOKABLE void selectLog(int row);
    // The loaded lines that pass the filter, as text.
    Q_INVOKABLE QString logText() const;
    Q_INVOKABLE void copyLog();
    Q_INVOKABLE void saveLog();

    Q_INVOKABLE void setIntervalsForTest(int healthMs, int followMs);

  signals:
    void sectionChanged();
    void healthChanged();
    void currentChanged();
    void logsChanged();
    void toast(const QString& message);

  private:
    BackendClient* client() const;
    bool active() const;
    void updatePolling();
    void sampleApp();
    void fetchNewLogs();
    void rebuildLogs();
    QVariantMap card(const QString& id) const;
    static void push(QList<double>* points, double value);

    QPointer<SiteManager> m_sites;
    QPointer<ShellViewModel> m_shell;
    QTimer m_healthTimer;
    QTimer m_followTimer;
    QJsonObject m_health;
    QString m_error;
    QHash<QString, QList<double>> m_history;
    QString m_currentCard = QStringLiteral("storage");

    // This app
    double m_appCpu = 0;
    qint64 m_appRss = 0;
    qint64 m_lastCpuTicks = -1;
    QElapsedTimer m_cpuClock;

    MapRows m_logRows;
    QList<QJsonObject> m_lines; // newest first
    QString m_logLevel = QStringLiteral("info");
    QString m_logQuery;
    bool m_follow = false;
    bool m_logsLoaded = false;
    QString m_logError;
    QJsonObject m_selectedLine;
};
