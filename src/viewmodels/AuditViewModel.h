// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QAbstractListModel>
#include <QDateTime>
#include <QJsonObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class BackendClient;
class SiteManager;
struct ApiError;

// One page after another of the activity log, as table rows.
class AuditEventModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
  public:
    enum Role {
        EventIdRole = Qt::UserRole + 1,
        TimeTextRole,
        UserTextRole,
        ActionTextRole,
        TargetTextRole,
        ResultTextRole,
        ResultStateRole,
    };

    explicit AuditEventModel(QObject* parent = nullptr) : QAbstractListModel(parent) {}
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void reset(const QList<QJsonObject>& events);
    void append(const QList<QJsonObject>& events);
    QJsonObject at(int row) const { return m_events.value(row); }

    static QString timeText(const QDateTime& at, const QDateTime& now);
    static QString userText(const QJsonObject& e);
    static QString targetText(const QJsonObject& e);
    static QString resultText(const QString& result);
    static QString resultState(const QString& result);

  private:
    QList<QJsonObject> m_events;
};

// The Audit area: the activity log of the active site with its filters, the
// selected entry, retention, and the Pro actions. The app never decides what
// is Pro: it sends the request and shows the server's pro_required message.
class AuditViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Audit)
    QML_SINGLETON
    Q_PROPERTY(AuditEventModel* events READ events CONSTANT)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool hasMore READ hasMore NOTIFY loadingChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)
    Q_PROPERTY(QString emptyText READ emptyText NOTIFY loadingChanged)

    // Filters. range: today, 24h, 7d, 30d or all.
    Q_PROPERTY(QString range READ range WRITE setRange NOTIFY filtersChanged)
    Q_PROPERTY(QVariantList ranges READ ranges CONSTANT)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY filtersChanged)
    Q_PROPERTY(QString actionFilter READ actionFilter WRITE setActionFilter NOTIFY filtersChanged)
    Q_PROPERTY(QString resultFilter READ resultFilter WRITE setResultFilter NOTIFY filtersChanged)
    // [{name, label}], from GET /audit/actions, "" first for all actions.
    Q_PROPERTY(QVariantList actions READ actions NOTIFY actionsChanged)
    Q_PROPERTY(QVariantList results READ results CONSTANT)

    Q_PROPERTY(int selectedRow READ selectedRow WRITE setSelectedRow NOTIFY selectedChanged)
    Q_PROPERTY(QString selectedTitle READ selectedTitle NOTIFY selectedChanged)
    Q_PROPERTY(QString selectedSubtitle READ selectedSubtitle NOTIFY selectedChanged)
    // [{label, value}] for the inspector.
    Q_PROPERTY(QVariantList selectedDetails READ selectedDetails NOTIFY selectedChanged)

    Q_PROPERTY(int retentionDays READ retentionDays NOTIFY settingsChanged)
    Q_PROPERTY(int maxRetentionDays READ maxRetentionDays NOTIFY settingsChanged)
    Q_PROPERTY(bool tamperProof READ tamperProof NOTIFY settingsChanged)
    Q_PROPERTY(QString retentionText READ retentionText NOTIFY settingsChanged)
    // The days in the retention field; back to the server's value whenever
    // settings arrive, a refused change included.
    Q_PROPERTY(int draftRetentionDays READ draftRetentionDays WRITE setDraftRetentionDays NOTIFY
                   draftRetentionDaysChanged)

    // From the user's permissions. Unknown permissions allow everything.
    Q_PROPERTY(bool canRead READ canRead NOTIFY permissionsChanged)
    Q_PROPERTY(bool canChangeSettings READ canChangeSettings NOTIFY permissionsChanged)
    Q_PROPERTY(QString settingsDisabledReason READ settingsDisabledReason NOTIFY permissionsChanged)

    // The answer to the last action the user started that the server
    // refused, shown where they clicked. noticePro: it was pro_required.
    Q_PROPERTY(QString noticeText READ noticeText NOTIFY noticeChanged)
    Q_PROPERTY(bool noticePro READ noticePro NOTIFY noticeChanged)
    Q_PROPERTY(QString noticeSource READ noticeSource NOTIFY noticeChanged)
    // The refusal carried a Learn more link (the backend sends one only when
    // it is configured with one); without it there is no link.
    Q_PROPERTY(bool canLearnMore READ canLearnMore NOTIFY noticeChanged)

  public:
    static AuditViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<AuditViewModel>::get();
    }

    explicit AuditViewModel(SiteManager* sites, QObject* parent = nullptr);

    AuditEventModel* events() { return &m_events; }
    bool loading() const { return m_loading; }
    bool hasMore() const { return !m_nextCursor.isEmpty(); }
    QString errorText() const { return m_errorText; }
    QString emptyText() const;

    QString range() const { return m_range; }
    void setRange(const QString& range);
    QVariantList ranges() const;
    QString query() const { return m_query; }
    void setQuery(const QString& query);
    QString actionFilter() const { return m_actionFilter; }
    void setActionFilter(const QString& action);
    QString resultFilter() const { return m_resultFilter; }
    void setResultFilter(const QString& result);
    QVariantList actions() const;
    QVariantList results() const;

    int selectedRow() const { return m_selectedRow; }
    void setSelectedRow(int row);
    QString selectedTitle() const;
    QString selectedSubtitle() const;
    QVariantList selectedDetails() const;

    int retentionDays() const { return m_retentionDays; }
    int maxRetentionDays() const { return m_maxRetentionDays; }
    bool tamperProof() const { return m_tamperProof; }
    QString retentionText() const;
    int draftRetentionDays() const { return m_draftRetentionDays; }
    void setDraftRetentionDays(int days);

    bool canRead() const;
    bool canChangeSettings() const;
    QString settingsDisabledReason() const;

    QString noticeText() const { return m_noticeText; }
    bool noticePro() const { return m_noticePro; }
    QString noticeSource() const { return m_noticeSource; }

    // The filters as query items (from, q, action, result).
    QList<QPair<QString, QString>> filterItems(const QDateTime& now) const;
    // The GET /audit/events path for these filters and cursor.
    QString eventsPath(const QString& cursor, const QDateTime& now) const;

    // Starts loading once the area is first shown, then follows the site.
    Q_INVOKABLE void activate();
    Q_INVOKABLE void reload();
    Q_INVOKABLE void loadMore();
    Q_INVOKABLE void setRetentionDays(int days);
    // The Pro actions. source names where the user clicked, so the notice
    // shows there: "toolbar", "reports", "redaction" or "retention".
    // format is csv or json.
    Q_INVOKABLE void exportLog(const QString& format = QStringLiteral("csv"));
    Q_INVOKABLE void openReports();
    Q_INVOKABLE void requestRedaction();
    Q_INVOKABLE void dismissNotice();
    Q_INVOKABLE void learnMore();
    // The page Learn more opens, empty when the server sent none.
    QString learnMoreUrl() const { return m_noticeLink; }
    bool canLearnMore() const { return !m_noticeLink.isEmpty(); }

    static constexpr int kPageSize = 100;
    static constexpr int kQueryDelayMs = 250;

  signals:
    void loadingChanged();
    void errorTextChanged();
    void filtersChanged();
    void actionsChanged();
    void selectedChanged();
    void settingsChanged();
    void draftRetentionDaysChanged();
    void permissionsChanged();
    void noticeChanged();
    // A message for a toast, for answers with no place on the page.
    void toast(const QString& message);

  private:
    BackendClient* client() const;
    void watchClient();
    void loadActions();
    void loadSettings();
    void fetchPage(bool append);
    void setLoading(bool loading);
    void setErrorText(const QString& text);
    void showRefusal(const ApiError& error, const QString& source);
    void filtersEdited();

    QPointer<SiteManager> m_sites;
    QPointer<BackendClient> m_client;
    AuditEventModel m_events;
    QTimer m_queryTimer;
    bool m_active = false;
    bool m_loading = false;
    int m_generation = 0;
    QString m_nextCursor;
    QString m_errorText;
    QString m_range = QStringLiteral("7d");
    QString m_query;
    QString m_actionFilter;
    QString m_resultFilter;
    QVariantList m_actions;
    QHash<QString, QString> m_actionLabels;
    int m_selectedRow = -1;
    int m_retentionDays = 0;
    int m_draftRetentionDays = 0;
    int m_maxRetentionDays = 0;
    bool m_tamperProof = false;
    QString m_noticeText;
    QString m_noticeSource;
    QString m_noticeLink;
    bool m_noticePro = false;
};
