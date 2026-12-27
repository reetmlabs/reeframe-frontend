// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "EventsViewModel.h"
#include "ApiError.h"
#include "BackendClient.h"
#include "CameraModel.h"
#include "ExportModel.h"
#include "ShellViewModel.h"
#include "SiteManager.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QRestReply>
#include <QUrlQuery>

namespace {

constexpr int kPollMs = 5000;
constexpr int kPageSize = 100;
constexpr int kCountLimit = 200;
// Playback starts this long before the event, to show what led up to it.
constexpr int kPreRollSecs = 5;
// An exported clip runs from this long before the event to this long after.
constexpr int kClipBeforeSecs = 10;
constexpr int kClipAfterSecs = 30;

struct TypeGroup {
    const char* id;
    const char* title;
    QStringList types;
};

const QList<TypeGroup>& typeGroups() {
    static const QList<TypeGroup> groups{
        {"motion", QT_TRANSLATE_NOOP("Events", "Motion"),
         {"motion_started", "motion_detected", "motion"}},
        {"tamper", QT_TRANSLATE_NOOP("Events", "Tamper"), {"tamper_detected", "scene_change"}},
        {"pipeline", QT_TRANSLATE_NOOP("Events", "Pipeline"), {"pipeline_run_failed"}},
        {"system", QT_TRANSLATE_NOOP("Events", "System"),
         {"camera_offline", "camera_online", "disk_low", "disk_recovered", "license_expiring"}},
    };
    return groups;
}

QStringList allGroups() {
    QStringList ids;
    for (const TypeGroup& g : typeGroups())
        ids << QLatin1String(g.id);
    return ids;
}

QDateTime occurredAt(const QJsonObject& e) {
    return QDateTime::fromString(e["occurred_at"].toString(), Qt::ISODateWithMs);
}

bool isSeen(const QJsonObject& e) { return e["acknowledgement"].isObject(); }

QString rfc3339(const QDateTime& t) { return t.toUTC().toString(Qt::ISODateWithMs); }

} // namespace

// ---------------------------------------------------------------- list

EventList::EventList(CameraModel* const* cameras, QObject* parent)
    : QAbstractListModel(parent), m_cameras(cameras) {}

int EventList::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_events.size());
}

QString EventList::titleOf(const QJsonObject& e) {
    const QString type = e["event_type"].toString();
    if (type.startsWith(QLatin1String("motion"))) return EventsViewModel::tr("Motion");
    if (type == QLatin1String("tamper_detected")) return EventsViewModel::tr("Tamper");
    if (type == QLatin1String("scene_change")) return EventsViewModel::tr("Scene changed");
    if (type == QLatin1String("camera_offline")) return EventsViewModel::tr("Camera offline");
    if (type == QLatin1String("camera_online")) return EventsViewModel::tr("Camera back online");
    if (type == QLatin1String("disk_low")) return EventsViewModel::tr("Disk almost full");
    if (type == QLatin1String("disk_recovered")) return EventsViewModel::tr("Disk space back");
    if (type == QLatin1String("pipeline_run_failed")) return EventsViewModel::tr("Pipeline run failed");
    if (type == QLatin1String("license_expiring")) return EventsViewModel::tr("Licence expiring");
    QString words = type;
    words.replace(QLatin1Char('_'), QLatin1Char(' '));
    return words.isEmpty() ? words : words.left(1).toUpper() + words.mid(1);
}

QString EventList::iconOf(const QJsonObject& e) {
    const QString type = e["event_type"].toString();
    if (type.startsWith(QLatin1String("motion"))) return QStringLiteral("walk");
    if (type == QLatin1String("tamper_detected") || type == QLatin1String("scene_change"))
        return QStringLiteral("eye-off");
    if (type.startsWith(QLatin1String("pipeline"))) return QStringLiteral("route");
    if (type == QLatin1String("camera_offline")) return QStringLiteral("video-off");
    if (type == QLatin1String("camera_online")) return QStringLiteral("video");
    if (type.startsWith(QLatin1String("disk"))) return QStringLiteral("database");
    if (type.startsWith(QLatin1String("license"))) return QStringLiteral("key");
    return QStringLiteral("bell");
}

QString EventList::toneOf(const QJsonObject& e) {
    const QString severity = e["severity"].toString();
    if (severity == QLatin1String("error")) return QStringLiteral("danger");
    if (severity == QLatin1String("warning")) return QStringLiteral("warning");
    return QStringLiteral("muted");
}

QString EventList::timeText(const QJsonObject& e, bool full) {
    const QDateTime at = occurredAt(e).toLocalTime();
    if (!at.isValid())
        return {};
    if (full)
        return QLocale().toString(at, QStringLiteral("d MMM yyyy, HH:mm:ss"));
    if (at.date() == QDate::currentDate())
        return at.toString(QStringLiteral("HH:mm:ss"));
    return QLocale().toString(at, QStringLiteral("d MMM, HH:mm"));
}

QString EventList::sourceOf(const QJsonObject& e) const {
    const QString cameraId = e["camera_id"].toString();
    if (!cameraId.isEmpty() && m_cameras && *m_cameras) {
        const QString name = (*m_cameras)->cameraById(cameraId).value("cameraName").toString();
        if (!name.isEmpty())
            return name;
    }
    const QJsonObject subject = e["subject"].toObject();
    if (subject["name"].isString())
        return subject["name"].toString();
    return cameraId.isEmpty() ? EventsViewModel::tr("System") : cameraId;
}

QVariant EventList::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_events.size())
        return {};
    const QJsonObject& e = m_events.at(index.row());
    switch (role) {
    case IdRole: return e["id"].toString();
    case TitleRole: return titleOf(e);
    case IconRole: return iconOf(e);
    case SourceRole: return sourceOf(e);
    case TimeTextRole: return timeText(e, false);
    case SeenRole: return isSeen(e);
    case SeenTextRole: {
        if (!isSeen(e))
            return EventsViewModel::tr("New");
        const QString who = e["acknowledgement"].toObject()["user_name"].toString();
        return who.isEmpty() ? EventsViewModel::tr("Seen") : EventsViewModel::tr("Seen by %1").arg(who);
    }
    case ToneRole: return toneOf(e);
    case SelectedRole: return e["id"].toString() == m_selected;
    default: return {};
    }
}

QHash<int, QByteArray> EventList::roleNames() const {
    return {{IdRole, "eventId"},     {TitleRole, "title"},       {IconRole, "iconName"},
            {SourceRole, "source"},  {TimeTextRole, "timeText"}, {SeenRole, "seen"},
            {SeenTextRole, "seenText"}, {ToneRole, "tone"},      {SelectedRole, "selected"}};
}

void EventList::setEvents(const QList<QJsonObject>& events) {
    beginResetModel();
    m_events = events;
    endResetModel();
}

void EventList::append(const QList<QJsonObject>& events) {
    QList<QJsonObject> fresh;
    for (const QJsonObject& e : events)
        if (indexOf(e["id"].toString()) < 0)
            fresh << e;
    if (fresh.isEmpty())
        return;
    beginInsertRows({}, m_events.size(), m_events.size() + fresh.size() - 1);
    m_events << fresh;
    endInsertRows();
}

void EventList::replace(const QJsonObject& event) {
    const int row = indexOf(event["id"].toString());
    if (row < 0)
        return;
    m_events[row] = event;
    emit dataChanged(index(row), index(row));
}

void EventList::setSelectedId(const QString& id) {
    const int before = indexOf(m_selected);
    m_selected = id;
    const int after = indexOf(id);
    for (int row : {before, after})
        if (row >= 0)
            emit dataChanged(index(row), index(row), {SelectedRole});
}

int EventList::indexOf(const QString& id) const {
    if (id.isEmpty())
        return -1;
    for (int i = 0; i < m_events.size(); ++i)
        if (m_events.at(i)["id"].toString() == id)
            return i;
    return -1;
}

// ---------------------------------------------------------------- view model

EventsViewModel::EventsViewModel(SiteManager* sites, CameraModel* cameras, ShellViewModel* shell,
                                 ExportModel* exports, QObject* parent)
    : QObject(parent), m_sites(sites), m_cameras(cameras), m_camerasRaw(cameras), m_shell(shell),
      m_exports(exports), m_list(&m_camerasRaw), m_types(allGroups()) {
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, &EventsViewModel::refresh);
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, &EventsViewModel::watchClient);
    if (m_shell)
        connect(m_shell, &ShellViewModel::currentAreaChanged, this, [this] {
            updatePolling();
            if (active())
                refresh();
        });
    if (m_cameras) {
        connect(m_cameras, &QAbstractItemModel::modelReset, this, &EventsViewModel::camerasChanged);
        connect(m_cameras, &QAbstractItemModel::rowsInserted, this, &EventsViewModel::camerasChanged);
        connect(m_cameras, &QAbstractItemModel::rowsRemoved, this, &EventsViewModel::camerasChanged);
    }
    if (m_exports) {
        connect(m_exports, &ExportModel::statusChanged, this, &EventsViewModel::exportChanged);
        connect(m_exports, &ExportModel::downloadCompleted, this, [this](const QString& path) {
            emit toast(tr("Clip saved to %1").arg(path));
        });
        connect(m_exports, &ExportModel::downloadFailed, this, &EventsViewModel::toast);
    }
    watchClient();
}

BackendClient* EventsViewModel::client() const {
    return m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
}

bool EventsViewModel::active() const {
    return m_shell && m_shell->currentArea() == QLatin1String("events");
}

void EventsViewModel::watchClient() {
    BackendClient* c = client();
    if (c != m_client) {
        if (m_client)
            disconnect(m_client, nullptr, this, nullptr);
        m_client = c;
        if (m_client) {
            connect(m_client, &BackendClient::permissionsChanged, this, [this] {
                emit selectionChanged();
                if (active())
                    refresh();
            });
        }
    }
    m_list.setEvents({});
    m_selected = {};
    m_attention = 0;
    emit selectionChanged();
    emit countChanged();
    if (active())
        refresh();
    updatePolling();
}

void EventsViewModel::updatePolling() {
    if (active() && !m_paused)
        m_poll.start();
    else
        m_poll.stop();
}

void EventsViewModel::setView(int view) {
    if (m_view == view)
        return;
    m_view = view;
    emit filterChanged();
    refresh();
}

void EventsViewModel::setPaused(bool paused) {
    if (m_paused == paused)
        return;
    m_paused = paused;
    emit pausedChanged();
    updatePolling();
    if (!paused)
        refresh();
}

void EventsViewModel::setLoading(bool loading) {
    if (m_loading == loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

QString EventsViewModel::attentionText() const {
    return m_attentionMore ? QStringLiteral("%1+").arg(m_attention) : QString::number(m_attention);
}

QString EventsViewModel::emptyText() const {
    if (m_list.rowCount() > 0 || m_loading)
        return {};
    if (!m_client || !m_client->hasSession())
        return tr("Connect to a site to see its events.");
    if (!m_client->permissions().contains(QStringLiteral("events.read")))
        return tr("Your role does not include events.");
    if (m_view == 0)
        return filtered() ? tr("Nothing needs attention with these filters.")
                          : tr("Nothing needs attention.");
    return tr("No events with these filters.");
}

void EventsViewModel::setRange(const QString& range) {
    if (m_range == range)
        return;
    m_range = range;
    emit filterChanged();
    refresh();
}

QVariantList EventsViewModel::ranges() const {
    auto item = [](const char* value, const QString& text) {
        return QVariantMap{{"value", QLatin1String(value)}, {"text", text}};
    };
    return {item("hour", tr("Last hour")), item("today", tr("Today")),
            item("yesterday", tr("Yesterday")), item("week", tr("Last 7 days"))};
}

void EventsViewModel::setCameraFilter(const QString& id) {
    if (m_camera == id)
        return;
    m_camera = id;
    emit filterChanged();
    refresh();
}

QVariantList EventsViewModel::cameraChoices() const {
    QVariantList out{QVariantMap{{"value", QString()}, {"text", tr("All cameras")}}};
    if (!m_cameras)
        return out;
    for (int r = 0; r < m_cameras->rowCount(); ++r) {
        const QModelIndex i = m_cameras->index(r);
        out << QVariantMap{{"value", i.data(CameraModel::CameraIdRole)},
                           {"text", i.data(CameraModel::CameraNameRole)}};
    }
    return out;
}

QVariantList EventsViewModel::typeChoices() const {
    QVariantList out;
    for (const TypeGroup& g : typeGroups()) {
        const QString id = QLatin1String(g.id);
        out << QVariantMap{{"value", id}, {"text", tr(g.title)}, {"on", m_types.contains(id)},
                           {"icon", id == QLatin1String("motion")     ? "walk"
                                    : id == QLatin1String("tamper")   ? "eye-off"
                                    : id == QLatin1String("pipeline") ? "route"
                                                                      : "alert-triangle"}};
    }
    return out;
}

void EventsViewModel::toggleType(const QString& type) {
    if (m_types.contains(type)) {
        if (m_types.size() == 1)
            return; // at least one type stays shown
        m_types.removeAll(type);
    } else {
        m_types << type;
    }
    emit filterChanged();
    refresh();
}

bool EventsViewModel::filtered() const {
    return m_range != QLatin1String("today") || !m_camera.isEmpty() ||
           m_types.size() != typeGroups().size();
}

QVariantList EventsViewModel::chips() const {
    QVariantList out;
    for (const QVariant& r : ranges())
        if (r.toMap().value("value") == m_range)
            out << QVariantMap{{"kind", "range"}, {"text", r.toMap().value("text")},
                               {"removable", m_range != QLatin1String("today")}};
    if (!m_camera.isEmpty() && m_cameras)
        out << QVariantMap{{"kind", "camera"},
                           {"text", m_cameras->cameraById(m_camera).value("cameraName", m_camera)},
                           {"removable", true}};
    if (m_types.size() != typeGroups().size()) {
        QStringList names;
        for (const TypeGroup& g : typeGroups())
            if (m_types.contains(QLatin1String(g.id)))
                names << tr(g.title);
        out << QVariantMap{{"kind", "types"}, {"text", names.join(QStringLiteral(", "))},
                           {"removable", true}};
    }
    return out;
}

void EventsViewModel::clearFilter(const QString& kind) {
    if (kind == QLatin1String("range"))
        m_range = QStringLiteral("today");
    else if (kind == QLatin1String("camera"))
        m_camera.clear();
    else if (kind == QLatin1String("types"))
        m_types = allGroups();
    emit filterChanged();
    refresh();
}

void EventsViewModel::resetFilters() {
    m_range = QStringLiteral("today");
    m_camera.clear();
    m_types = allGroups();
    emit filterChanged();
    refresh();
}

QStringList EventsViewModel::serverTypes() const {
    QStringList out;
    for (const TypeGroup& g : typeGroups())
        if (m_types.contains(QLatin1String(g.id)))
            out << g.types;
    return out;
}

QString EventsViewModel::query(bool attentionOnly, const QString& cursor, int limit) const {
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime midnight(now.date(), QTime(0, 0));
    QDateTime from, to;
    if (m_range == QLatin1String("hour"))
        from = now.addSecs(-3600);
    else if (m_range == QLatin1String("yesterday")) {
        from = midnight.addDays(-1);
        to = midnight;
    } else if (m_range == QLatin1String("week"))
        from = now.addDays(-7);
    else
        from = midnight;
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("from"), rfc3339(from));
    if (to.isValid())
        q.addQueryItem(QStringLiteral("to"), rfc3339(to));
    if (!m_camera.isEmpty())
        q.addQueryItem(QStringLiteral("camera_id"), m_camera);
    q.addQueryItem(QStringLiteral("type"), serverTypes().join(QLatin1Char(',')));
    if (attentionOnly)
        q.addQueryItem(QStringLiteral("acknowledged"), QStringLiteral("false"));
    if (!cursor.isEmpty())
        q.addQueryItem(QStringLiteral("cursor"), cursor);
    q.addQueryItem(QStringLiteral("limit"), QString::number(limit));
    return QStringLiteral("/events?") + q.toString(QUrl::FullyEncoded);
}

void EventsViewModel::refresh() {
    BackendClient* c = client();
    if (!c || !c->hasSession() || !c->permissions().contains(QStringLiteral("events.read"))) {
        emit loadingChanged();
        return;
    }
    const int generation = ++m_generation;
    if (m_list.rowCount() == 0)
        setLoading(true);
    c->get(query(m_view == 0, {}, kPageSize), this, [this, generation](QRestReply& reply) {
        if (generation != m_generation)
            return;
        setLoading(false);
        if (!reply.isSuccess())
            return;
        const QJsonObject page = QJsonDocument::fromJson(reply.readBody()).object();
        QList<QJsonObject> events;
        for (const QJsonValue& v : page["events"].toArray())
            events << v.toObject();
        m_cursor = page["next_cursor"].toString();
        m_list.setEvents(events);
        m_list.setSelectedId(m_selected["id"].toString());
        // A newer copy of the selected event, if it is still listed.
        const int row = m_list.indexOf(m_selected["id"].toString());
        if (row >= 0 && m_list.at(row) != m_selected) {
            m_selected = m_list.at(row);
            emit selectionChanged();
        } else {
            emit selectionChanged();
        }
        emit loadingChanged();
        emit countChanged();
    });
    fetchCount();
}

void EventsViewModel::fetchCount() {
    BackendClient* c = client();
    if (!c)
        return;
    const int generation = m_generation;
    c->get(query(true, {}, kCountLimit), this, [this, generation](QRestReply& reply) {
        if (generation != m_generation || !reply.isSuccess())
            return;
        const QJsonObject page = QJsonDocument::fromJson(reply.readBody()).object();
        m_attention = int(page["events"].toArray().size());
        m_attentionMore = page["next_cursor"].isString();
        emit countChanged();
    });
}

void EventsViewModel::loadMore() {
    BackendClient* c = client();
    if (!c || m_cursor.isEmpty() || m_loading)
        return;
    const int generation = m_generation;
    setLoading(true);
    c->get(query(m_view == 0, m_cursor, kPageSize), this, [this, generation](QRestReply& reply) {
        setLoading(false);
        if (generation != m_generation || !reply.isSuccess())
            return;
        const QJsonObject page = QJsonDocument::fromJson(reply.readBody()).object();
        QList<QJsonObject> events;
        for (const QJsonValue& v : page["events"].toArray())
            events << v.toObject();
        m_cursor = page["next_cursor"].toString();
        m_list.append(events);
        emit loadingChanged();
    });
}

void EventsViewModel::setSelected(const QJsonObject& event) {
    m_selected = event;
    m_list.setSelectedId(event["id"].toString());
    emit selectionChanged();
    replay();
}

void EventsViewModel::select(int row) {
    if (row >= 0 && row < m_list.rowCount())
        setSelected(m_list.at(row));
}

int EventsViewModel::selectedRow() const {
    return m_list.indexOf(m_selected["id"].toString());
}

void EventsViewModel::selectNext() {
    const int row = selectedRow();
    if (row + 1 < m_list.rowCount())
        select(row + 1);
    else if (hasMore())
        loadMore();
}

void EventsViewModel::selectPrevious() {
    const int row = selectedRow();
    select(row < 0 ? 0 : row - 1);
}

void EventsViewModel::replay() {
    const QDateTime at = occurredAt(m_selected);
    // A new value each time, so playing the same event again seeks.
    const QString instant = at.isValid() ? rfc3339(at.addSecs(-kPreRollSecs)) : QString();
    m_playInstant.clear();
    emit playInstantChanged();
    m_playInstant = instant;
    emit playInstantChanged();
}

QString EventsViewModel::selectedTitle() const {
    return hasSelection() ? EventList::titleOf(m_selected) : QString();
}
QString EventsViewModel::selectedIcon() const {
    return hasSelection() ? EventList::iconOf(m_selected) : QString();
}
QString EventsViewModel::selectedTone() const {
    return hasSelection() ? EventList::toneOf(m_selected) : QString();
}
QString EventsViewModel::selectedSource() const {
    return hasSelection() ? m_list.sourceOf(m_selected) : QString();
}
QString EventsViewModel::selectedTime() const {
    return hasSelection() ? EventList::timeText(m_selected, true) : QString();
}
bool EventsViewModel::selectedSeen() const { return isSeen(m_selected); }

QVariantList EventsViewModel::selectedDetails() const {
    if (!hasSelection())
        return {};
    QVariantList rows;
    auto row = [&rows](const QString& label, const QString& value, const QString& tone = {}) {
        if (!value.isEmpty())
            rows << QVariantMap{{"label", label}, {"value", value}, {"tone", tone}};
    };
    row(tr("Time"), EventList::timeText(m_selected, true));
    row(m_selected["camera_id"].isString() ? tr("Camera") : tr("Source"), m_list.sourceOf(m_selected));
    const QString severity = m_selected["severity"].toString();
    row(tr("Severity"), severity == QLatin1String("error")     ? tr("Error")
                        : severity == QLatin1String("warning") ? tr("Warning")
                                                               : tr("Information"),
        EventList::toneOf(m_selected));
    row(tr("Message"), m_selected["message"].toString());
    const QJsonObject payload = m_selected["payload"].toObject();
    row(tr("Error"), payload["error"].toString(), QStringLiteral("danger"));
    if (isSeen(m_selected)) {
        const QJsonObject ack = m_selected["acknowledgement"].toObject();
        const QDateTime at = QDateTime::fromString(ack["at"].toString(), Qt::ISODateWithMs).toLocalTime();
        const QString who = ack["user_name"].toString();
        row(tr("State"), who.isEmpty() ? tr("Acknowledged") : tr("Acknowledged by %1").arg(who));
        row(tr("When"), QLocale().toString(at, QStringLiteral("d MMM yyyy, HH:mm")));
        row(tr("Note"), ack["note"].toString());
    } else {
        row(tr("State"), tr("Not acknowledged"), QStringLiteral("danger"));
    }
    return rows;
}

QString EventsViewModel::playCameraId() const { return m_selected["camera_id"].toString(); }

bool EventsViewModel::canAcknowledge() const {
    return hasSelection() && !isSeen(m_selected) && m_client &&
           m_client->permissions().contains(QStringLiteral("events.acknowledge"));
}

QString EventsViewModel::acknowledgeReason() const {
    if (!hasSelection() || isSeen(m_selected))
        return {};
    return canAcknowledge() ? QString() : tr("Your role can't acknowledge events.");
}

bool EventsViewModel::canMarkAllSeen() const {
    if (!m_client || !m_client->permissions().contains(QStringLiteral("events.acknowledge")))
        return false;
    for (const QJsonObject& e : m_list.events())
        if (!isSeen(e))
            return true;
    return false;
}

void EventsViewModel::acknowledge(const QString& note) {
    BackendClient* c = client();
    if (!c || !canAcknowledge())
        return;
    const QString id = m_selected["id"].toString();
    const QJsonObject body = note.trimmed().isEmpty() ? QJsonObject{}
                                                      : QJsonObject{{"note", note.trimmed()}};
    c->post("/events/" + id + "/acknowledge", QJsonDocument(body), this,
            [this, id](QRestReply& reply) {
                if (!reply.isSuccess()) {
                    emit toast(ApiError::fromReply(reply).text());
                    return;
                }
                const QJsonObject event = QJsonDocument::fromJson(reply.readBody()).object();
                m_list.replace(event);
                if (m_selected["id"].toString() == id) {
                    m_selected = event;
                    emit selectionChanged();
                }
                fetchCount();
                emit countChanged();
            });
}

void EventsViewModel::markAllSeen() {
    BackendClient* c = client();
    if (!c || !canMarkAllSeen())
        return;
    QJsonArray ids;
    for (const QJsonObject& e : m_list.events())
        if (!isSeen(e))
            ids << e["id"];
    c->post("/events/acknowledge", QJsonDocument(QJsonObject{{"event_ids", ids}}), this,
            [this, n = ids.size()](QRestReply& reply) {
                if (!reply.isSuccess()) {
                    emit toast(ApiError::fromReply(reply).text());
                    return;
                }
                emit toast(n == 1 ? tr("1 event marked as seen.") : tr("%1 events marked as seen.").arg(n));
                refresh();
            });
}

void EventsViewModel::exportClip() {
    const QDateTime at = occurredAt(m_selected);
    if (!m_exports || playCameraId().isEmpty() || !at.isValid())
        return;
    m_exportEventId = m_selected["id"].toString();
    m_exports->requestExport(playCameraId(), rfc3339(at.addSecs(-kClipBeforeSecs)),
                             rfc3339(at.addSecs(kClipAfterSecs)));
    emit exportChanged();
}

QString EventsViewModel::exportText() const {
    if (!m_exports || m_exportEventId.isEmpty() || m_exportEventId != m_selected["id"].toString())
        return {};
    const QString s = m_exports->status();
    if (s == QLatin1String("pending") || s == QLatin1String("processing"))
        return tr("Preparing the clip");
    if (s == QLatin1String("completed"))
        return tr("The clip is ready.");
    if (s == QLatin1String("failed"))
        return m_exports->error().isEmpty() ? tr("The clip could not be made.") : m_exports->error();
    return {};
}

bool EventsViewModel::canSaveExport() const {
    return !exportText().isEmpty() && m_exports->status() == QLatin1String("completed");
}

void EventsViewModel::saveExport() {
    if (!canSaveExport())
        return;
    const QString path = m_exports->chooseSaveLocation();
    if (!path.isEmpty())
        m_exports->downloadTo(path);
}
