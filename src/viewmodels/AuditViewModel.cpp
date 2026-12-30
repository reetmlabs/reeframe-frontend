// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AuditViewModel.h"

#include "ApiError.h"
#include "BackendClient.h"
#include "SiteManager.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QRestReply>
#include <QUrl>
#include <QUrlQuery>

namespace {

QString tr(const char* text) { return QCoreApplication::translate("Audit", text); }

const QString kAuditRead = QStringLiteral("audit.read");
const QString kSettingsWrite = QStringLiteral("settings.write");

} // namespace

// ---------------------------------------------------------------- rows

int AuditEventModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_events.size());
}

QVariant AuditEventModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_events.size())
        return {};
    const QJsonObject& e = m_events.at(index.row());
    switch (role) {
    case EventIdRole:
        return e.value(QLatin1String("id")).toString();
    case TimeTextRole:
        return timeText(QDateTime::fromString(e.value(QLatin1String("occurred_at")).toString(),
                                              Qt::ISODateWithMs),
                        QDateTime::currentDateTime());
    case UserTextRole:
        return userText(e);
    case ActionTextRole:
    case Qt::DisplayRole:
        return e.value(QLatin1String("action_label")).toString();
    case TargetTextRole:
        return targetText(e);
    case ResultTextRole:
        return resultText(e.value(QLatin1String("result")).toString());
    case ResultStateRole:
        return resultState(e.value(QLatin1String("result")).toString());
    }
    return {};
}

QHash<int, QByteArray> AuditEventModel::roleNames() const {
    return {{EventIdRole, "eventId"},       {TimeTextRole, "timeText"},
            {UserTextRole, "userText"},     {ActionTextRole, "actionText"},
            {TargetTextRole, "targetText"}, {ResultTextRole, "resultText"},
            {ResultStateRole, "resultState"}};
}

void AuditEventModel::reset(const QList<QJsonObject>& events) {
    beginResetModel();
    m_events = events;
    endResetModel();
}

void AuditEventModel::append(const QList<QJsonObject>& events) {
    if (events.isEmpty())
        return;
    beginInsertRows({}, int(m_events.size()), int(m_events.size() + events.size() - 1));
    m_events.append(events);
    endInsertRows();
}

QString AuditEventModel::timeText(const QDateTime& at, const QDateTime& now) {
    if (!at.isValid())
        return {};
    const QDateTime local = at.toLocalTime();
    const QLocale locale;
    if (local.date() == now.toLocalTime().date())
        return locale.toString(local.time(), QStringLiteral("HH:mm:ss"));
    return locale.toString(local, QStringLiteral("dd.MM. HH:mm"));
}

QString AuditEventModel::userText(const QJsonObject& e) {
    const QString name = e.value(QLatin1String("user_name")).toString();
    if (!name.isEmpty())
        return name;
    return e.value(QLatin1String("user_id")).isNull() ? tr("System") : tr("Unknown user");
}

QString AuditEventModel::targetText(const QJsonObject& e) {
    // The name the target had when the entry was written; older servers send
    // only the id.
    const QString name = e.value(QLatin1String("target_name")).toString();
    if (!name.isEmpty())
        return name;
    const QString type = e.value(QLatin1String("target_type")).toString();
    const QString id = e.value(QLatin1String("target_id")).toString();
    if (id.isEmpty())
        return type;
    return type.isEmpty() ? id : QStringLiteral("%1 %2").arg(type, id);
}

QString AuditEventModel::resultText(const QString& result) {
    if (result == QLatin1String("success"))
        return tr("Done");
    if (result == QLatin1String("denied"))
        return tr("Denied");
    if (result == QLatin1String("failed"))
        return tr("Failed");
    return result;
}

QString AuditEventModel::resultState(const QString& result) {
    if (result == QLatin1String("denied"))
        return QStringLiteral("warning");
    if (result == QLatin1String("failed"))
        return QStringLiteral("danger");
    return QStringLiteral("ok");
}

// ---------------------------------------------------------------- view model

AuditViewModel::AuditViewModel(SiteManager* sites, QObject* parent)
    : QObject(parent), m_sites(sites) {
    m_queryTimer.setSingleShot(true);
    m_queryTimer.setInterval(kQueryDelayMs);
    connect(&m_queryTimer, &QTimer::timeout, this, &AuditViewModel::reload);
    connect(this, &AuditViewModel::settingsChanged, this,
            [this] { setDraftRetentionDays(m_retentionDays); });
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, &AuditViewModel::watchClient);
    watchClient();
}

BackendClient* AuditViewModel::client() const {
    return m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
}

void AuditViewModel::watchClient() {
    BackendClient* c = client();
    if (c != m_client) {
        if (m_client)
            disconnect(m_client, nullptr, this, nullptr);
        m_client = c;
        if (m_client) {
            connect(m_client, &BackendClient::permissionsChanged, this, [this] {
                emit permissionsChanged();
                if (m_active && m_events.rowCount() == 0)
                    reload();
            });
            connect(m_client, &BackendClient::sessionChanged, this, [this] {
                if (m_active && m_client && m_client->hasSession() && m_events.rowCount() == 0)
                    reload();
            });
        }
        emit permissionsChanged();
    }
    if (m_active)
        reload();
}

QString AuditViewModel::emptyText() const {
    if (m_loading || m_events.rowCount() > 0)
        return {};
    if (!m_client || !m_client->hasSession())
        return tr("Connect to a site and sign in to see its activity log.");
    if (!canRead())
        return tr("Your role does not include the activity log.");
    if (!m_query.isEmpty() || !m_actionFilter.isEmpty() || !m_resultFilter.isEmpty())
        return tr("Nothing matches these filters.");
    return tr("Nothing recorded in this time range.");
}

void AuditViewModel::setRange(const QString& range) {
    if (range == m_range)
        return;
    m_range = range;
    filtersEdited();
    reload();
}

QVariantList AuditViewModel::ranges() const {
    auto r = [](const char* id, const char* text) {
        return QVariantMap{{QStringLiteral("value"), QLatin1String(id)},
                           {QStringLiteral("text"), tr(text)}};
    };
    return {r("today", "Today"), r("24h", "Last 24 hours"), r("7d", "Last 7 days"),
            r("30d", "Last 30 days"), r("all", "Everything kept")};
}

void AuditViewModel::setQuery(const QString& query) {
    if (query == m_query)
        return;
    m_query = query;
    filtersEdited();
    m_queryTimer.start();
}

void AuditViewModel::setActionFilter(const QString& action) {
    if (action == m_actionFilter)
        return;
    m_actionFilter = action;
    filtersEdited();
    reload();
}

void AuditViewModel::setResultFilter(const QString& result) {
    if (result == m_resultFilter)
        return;
    m_resultFilter = result;
    filtersEdited();
    reload();
}

void AuditViewModel::filtersEdited() { emit filtersChanged(); }

QVariantList AuditViewModel::actions() const {
    QVariantList list{QVariantMap{{QStringLiteral("name"), QString()},
                                  {QStringLiteral("label"), tr("All actions")}}};
    list.append(m_actions);
    return list;
}

QVariantList AuditViewModel::results() const {
    auto r = [](const char* id, const QString& text) {
        return QVariantMap{{QStringLiteral("value"), QLatin1String(id)},
                           {QStringLiteral("text"), text}};
    };
    return {r("", tr("Any result")), r("success", AuditEventModel::resultText("success")),
            r("denied", AuditEventModel::resultText("denied")),
            r("failed", AuditEventModel::resultText("failed"))};
}

void AuditViewModel::setSelectedRow(int row) {
    if (row < -1 || row >= m_events.rowCount())
        row = -1;
    if (row == m_selectedRow)
        return;
    m_selectedRow = row;
    emit selectedChanged();
}

QString AuditViewModel::selectedTitle() const {
    return m_events.at(m_selectedRow).value(QLatin1String("action_label")).toString();
}

QString AuditViewModel::selectedSubtitle() const {
    const QJsonObject e = m_events.at(m_selectedRow);
    if (e.isEmpty())
        return {};
    const QDateTime at =
        QDateTime::fromString(e.value(QLatin1String("occurred_at")).toString(), Qt::ISODateWithMs);
    return QStringLiteral("%1 · %2").arg(QLocale().toString(at.toLocalTime(), QLocale::ShortFormat),
                                         AuditEventModel::userText(e));
}

QVariantList AuditViewModel::selectedDetails() const {
    const QJsonObject e = m_events.at(m_selectedRow);
    if (e.isEmpty())
        return {};
    QVariantList rows;
    auto add = [&rows](const QString& label, const QString& value) {
        if (!value.isEmpty())
            rows << QVariantMap{{QStringLiteral("label"), label}, {QStringLiteral("value"), value}};
    };
    const QDateTime at =
        QDateTime::fromString(e.value(QLatin1String("occurred_at")).toString(), Qt::ISODateWithMs);
    add(tr("Time"), QLocale().toString(at.toLocalTime(), QStringLiteral("dd.MM.yyyy HH:mm:ss")));
    add(tr("User"), AuditEventModel::userText(e));
    add(tr("Role"), e.value(QLatin1String("user_role")).toString());
    add(tr("Action"), e.value(QLatin1String("action_label")).toString());
    add(tr("Target"), AuditEventModel::targetText(e));
    if (!e.value(QLatin1String("target_name")).toString().isEmpty())
        add(tr("Target id"), e.value(QLatin1String("target_id")).toString());
    add(tr("Result"), AuditEventModel::resultText(e.value(QLatin1String("result")).toString()));
    add(tr("From"), e.value(QLatin1String("client_addr")).toString());
    const QJsonObject detail = e.value(QLatin1String("detail")).toObject();
    QStringList fields;
    for (const QJsonValue& f : detail.value(QLatin1String("fields")).toArray())
        fields << f.toString();
    add(tr("Changed"), fields.join(QStringLiteral(", ")));
    add(tr("New role"), detail.value(QLatin1String("role")).toString());
    if (detail.contains(QLatin1String("enabled")))
        add(tr("Enabled"), detail.value(QLatin1String("enabled")).toBool() ? tr("Yes") : tr("No"));
    add(tr("Username"), detail.value(QLatin1String("username")).toString());
    add(tr("Reason"), detail.value(QLatin1String("reason")).toString());
    return rows;
}

QString AuditViewModel::retentionText() const {
    if (m_retentionDays <= 0)
        return {};
    return m_tamperProof
               ? tr("Entries are kept for %1 days in tamper-proof storage.").arg(m_retentionDays)
               : tr("Entries are kept for %1 days.").arg(m_retentionDays);
}

bool AuditViewModel::canRead() const { return !m_client || m_client->allows(kAuditRead); }

bool AuditViewModel::canChangeSettings() const {
    return !m_client || m_client->allows(kSettingsWrite);
}

QString AuditViewModel::settingsDisabledReason() const {
    return canChangeSettings() ? QString() : tr("Needs the settings.write permission (Admin)");
}

QList<QPair<QString, QString>> AuditViewModel::filterItems(const QDateTime& now) const {
    QList<QPair<QString, QString>> items;
    QDateTime from;
    if (m_range == QLatin1String("today"))
        from = QDateTime(now.toLocalTime().date(), QTime(0, 0));
    else if (m_range == QLatin1String("24h"))
        from = now.addSecs(-24 * 3600);
    else if (m_range == QLatin1String("7d"))
        from = now.addDays(-7);
    else if (m_range == QLatin1String("30d"))
        from = now.addDays(-30);
    if (from.isValid())
        items.append({QStringLiteral("from"), from.toUTC().toString(Qt::ISODate)});
    if (!m_query.trimmed().isEmpty())
        items.append({QStringLiteral("q"), m_query.trimmed()});
    if (!m_actionFilter.isEmpty())
        items.append({QStringLiteral("action"), m_actionFilter});
    if (!m_resultFilter.isEmpty())
        items.append({QStringLiteral("result"), m_resultFilter});
    return items;
}

QString AuditViewModel::eventsPath(const QString& cursor, const QDateTime& now) const {
    QUrlQuery q;
    for (const auto& item : filterItems(now))
        q.addQueryItem(item.first, item.second);
    if (!cursor.isEmpty())
        q.addQueryItem(QStringLiteral("cursor"), cursor);
    q.addQueryItem(QStringLiteral("limit"), QString::number(kPageSize));
    // A bare "+" reads as a space on the server.
    return QStringLiteral("/audit/events?") +
           q.query(QUrl::FullyEncoded).replace(QLatin1Char('+'), QLatin1String("%2B"));
}

void AuditViewModel::activate() {
    if (m_active)
        return;
    m_active = true;
    reload();
}

void AuditViewModel::reload() {
    m_queryTimer.stop();
    if (!m_active)
        return;
    if (m_actions.isEmpty())
        loadActions();
    loadSettings();
    fetchPage(false);
}

void AuditViewModel::loadMore() {
    if (!m_loading && hasMore())
        fetchPage(true);
}

void AuditViewModel::fetchPage(bool append) {
    BackendClient* c = client();
    const int generation = ++m_generation;
    if (!append) {
        m_nextCursor.clear();
        setSelectedRow(-1);
        m_events.reset({});
    }
    if (!c || !c->hasSession() || !canRead()) {
        setLoading(false);
        return;
    }
    setErrorText({});
    setLoading(true);
    c->get(eventsPath(append ? m_nextCursor : QString(), QDateTime::currentDateTimeUtc()), this,
           [this, generation, append](QRestReply& reply) {
               // A newer request (filter change, reload) replaced this one.
               if (generation != m_generation)
                   return;
               if (!reply.isSuccess()) {
                   m_nextCursor.clear();
                   setErrorText(ApiError::fromReply(reply).text());
                   setLoading(false);
                   return;
               }
               const auto doc = reply.readJson();
               const QJsonObject page = doc ? doc->object() : QJsonObject();
               QList<QJsonObject> rows;
               for (const QJsonValue& v : page.value(QLatin1String("events")).toArray())
                   rows << v.toObject();
               if (append)
                   m_events.append(rows);
               else
                   m_events.reset(rows);
               m_nextCursor = page.value(QLatin1String("next_cursor")).toString();
               setLoading(false);
           });
}

void AuditViewModel::loadActions() {
    BackendClient* c = client();
    if (!c || !c->hasSession() || !canRead())
        return;
    c->get(QStringLiteral("/audit/actions"), this, [this](QRestReply& reply) {
        if (!reply.isSuccess())
            return;
        const auto doc = reply.readJson();
        m_actions.clear();
        m_actionLabels.clear();
        for (const QJsonValue& v : doc ? doc->array() : QJsonArray()) {
            const QJsonObject a = v.toObject();
            m_actionLabels.insert(a.value(QLatin1String("name")).toString(),
                                  a.value(QLatin1String("label")).toString());
            m_actions << QVariantMap{{QStringLiteral("name"), a.value(QLatin1String("name")).toString()},
                                     {QStringLiteral("label"), a.value(QLatin1String("label")).toString()}};
        }
        emit actionsChanged();
    });
}

void AuditViewModel::loadSettings() {
    BackendClient* c = client();
    if (!c || !c->hasSession() || !canRead())
        return;
    c->get(QStringLiteral("/audit/settings"), this, [this](QRestReply& reply) {
        if (!reply.isSuccess())
            return;
        const auto doc = reply.readJson();
        const QJsonObject s = doc ? doc->object() : QJsonObject();
        m_retentionDays = s.value(QLatin1String("retention_days")).toInt();
        m_maxRetentionDays = s.value(QLatin1String("max_retention_days")).toInt();
        m_tamperProof = s.value(QLatin1String("tamper_proof")).toBool();
        emit settingsChanged();
    });
}

void AuditViewModel::setDraftRetentionDays(int days) {
    if (days == m_draftRetentionDays)
        return;
    m_draftRetentionDays = days;
    emit draftRetentionDaysChanged();
}

void AuditViewModel::setRetentionDays(int days) {
    BackendClient* c = client();
    if (!c || days < 1)
        return;
    dismissNotice();
    c->patch(QStringLiteral("/audit/settings"),
             QJsonDocument(QJsonObject{{QStringLiteral("retention_days"), days}}), this,
             [this](QRestReply& reply) {
                 if (!reply.isSuccess()) {
                     showRefusal(ApiError::fromReply(reply), QStringLiteral("retention"));
                     // Show the value the server still has.
                     emit settingsChanged();
                     return;
                 }
                 const auto doc = reply.readJson();
                 const QJsonObject s = doc ? doc->object() : QJsonObject();
                 m_retentionDays = s.value(QLatin1String("retention_days")).toInt(m_retentionDays);
                 m_maxRetentionDays = s.value(QLatin1String("max_retention_days")).toInt(m_maxRetentionDays);
                 m_tamperProof = s.value(QLatin1String("tamper_proof")).toBool(m_tamperProof);
                 emit settingsChanged();
                 emit toast(tr("Retention set to %1 days").arg(m_retentionDays));
             });
}

void AuditViewModel::exportLog(const QString& format) {
    BackendClient* c = client();
    if (!c)
        return;
    dismissNotice();
    // The same filters as the table, and the file format (csv or json).
    QJsonObject body{{QStringLiteral("format"), format}};
    for (const auto& item : filterItems(QDateTime::currentDateTimeUtc()))
        body.insert(item.first, item.second);
    c->post(QStringLiteral("/audit/export"), QJsonDocument(body), this, [this](QRestReply& reply) {
        if (!reply.isSuccess()) {
            showRefusal(ApiError::fromReply(reply), QStringLiteral("toolbar"));
            return;
        }
        emit toast(tr("Export requested"));
    });
}

void AuditViewModel::openReports() {
    BackendClient* c = client();
    if (!c)
        return;
    dismissNotice();
    c->get(QStringLiteral("/audit/reports"), this, [this](QRestReply& reply) {
        if (!reply.isSuccess())
            showRefusal(ApiError::fromReply(reply), QStringLiteral("reports"));
    });
}

void AuditViewModel::requestRedaction() {
    BackendClient* c = client();
    if (!c)
        return;
    dismissNotice();
    const QJsonObject e = m_events.at(m_selectedRow);
    QJsonObject body;
    if (!e.isEmpty())
        body.insert(QStringLiteral("event_ids"), QJsonArray{e.value(QLatin1String("id"))});
    c->post(QStringLiteral("/audit/redactions"), QJsonDocument(body), this, [this](QRestReply& reply) {
        if (!reply.isSuccess()) {
            showRefusal(ApiError::fromReply(reply), QStringLiteral("redaction"));
            return;
        }
        emit toast(tr("Redaction requested"));
    });
}

void AuditViewModel::showRefusal(const ApiError& error, const QString& source) {
    m_noticeText = error.text();
    m_noticePro = error.isProRequired();
    m_noticeSource = source;
    m_noticeLink = error.learnMoreUrl;
    emit noticeChanged();
}

void AuditViewModel::dismissNotice() {
    if (m_noticeText.isEmpty())
        return;
    m_noticeText.clear();
    m_noticeSource.clear();
    m_noticeLink.clear();
    m_noticePro = false;
    emit noticeChanged();
}

void AuditViewModel::learnMore() {
    if (canLearnMore())
        QDesktopServices::openUrl(QUrl(m_noticeLink));
}

void AuditViewModel::setLoading(bool loading) {
    // Always notify: hasMore and emptyText follow the same signal.
    m_loading = loading;
    emit loadingChanged();
}

void AuditViewModel::setErrorText(const QString& text) {
    if (text == m_errorText)
        return;
    m_errorText = text;
    emit errorTextChanged();
}
