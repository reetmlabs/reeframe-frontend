// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "SearchViewModel.h"
#include "AppPrefs.h"
#include "BackendClient.h"
#include "CameraModel.h"
#include "CommandRegistry.h"
#include "EventTypes.h"
#include "ExportJobs.h"
#include "ShellViewModel.h"
#include "SiteManager.h"
#include "TimeRangePickerModel.h"
#include "TreeListModel.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRestReply>
#include <QUrlQuery>
#include <algorithm>

namespace {

constexpr qint64 kMaxWindowMs = 7LL * 24 * 3600 * 1000;
constexpr int kEventLimit = 200;

QString rfc3339(qint64 ms) {
    return QDateTime::fromMSecsSinceEpoch(ms).toUTC().toString(Qt::ISODateWithMs);
}

qint64 parse(const QJsonValue& v) {
    return QDateTime::fromString(v.toString(), Qt::ISODateWithMs).toMSecsSinceEpoch();
}

QString duration(qint64 ms) {
    const qint64 s = ms / 1000;
    if (s < 60)
        return SearchViewModel::tr("%1 s").arg(s);
    if (s < 3600)
        return SearchViewModel::tr("%1 min %2 s").arg(s / 60).arg(s % 60);
    return SearchViewModel::tr("%1 h %2 min").arg(s / 3600).arg((s % 3600) / 60);
}

} // namespace

qint64 jumpMs() {
    const AppPrefs* prefs = QmlInstance<AppPrefs>::find();
    return (prefs ? prefs->jumpSeconds() : 10) * 1000LL;
}

// ---------------------------------------------------------------- lanes

int SearchLanes::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_lanes.size());
}

QVariant SearchLanes::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_lanes.size())
        return {};
    const Lane& l = m_lanes.at(index.row());
    switch (role) {
    case CameraIdRole: return l.cameraId;
    case NameRole: return l.name;
    case PreviewRole: return l.cameraId == m_preview;
    case MarkersRole: return l.markers;
    case SpansRole: {
        const double span = double(std::max<qint64>(1, m_end - m_start));
        QVariantList out;
        for (const auto& [from, to] : l.spans) {
            const double a = std::clamp((from - m_start) / span, 0.0, 1.0);
            const double b = std::clamp((to - m_start) / span, 0.0, 1.0);
            if (b > a)
                out << QVariantMap{{"from", a}, {"width", b - a}};
        }
        return out;
    }
    default: return {};
    }
}

QHash<int, QByteArray> SearchLanes::roleNames() const {
    return {{CameraIdRole, "cameraId"}, {NameRole, "name"}, {SpansRole, "spans"},
            {MarkersRole, "markers"}, {PreviewRole, "preview"}};
}

void SearchLanes::setLanes(const QList<Lane>& lanes, qint64 start, qint64 end) {
    beginResetModel();
    m_lanes = lanes;
    m_start = start;
    m_end = end;
    endResetModel();
}

void SearchLanes::setPreview(const QString& cameraId) {
    m_preview = cameraId;
    if (!m_lanes.isEmpty())
        emit dataChanged(index(0), index(int(m_lanes.size()) - 1), {PreviewRole});
}

// ---------------------------------------------------------------- view model

SearchViewModel::SearchViewModel(SiteManager* sites, CameraModel* cameras, ShellViewModel* shell,
                                 CommandRegistry* commands, ExportJobs* jobs, QObject* parent)
    : QObject(parent), m_sites(sites), m_cameras(cameras), m_shell(shell), m_commands(commands),
      m_jobs(jobs), m_range(new TimeRangePickerModel(this)), m_tree(new TreeListModel(this)),
      m_types(EventTypes::allIds()) {
    m_range->choose(QStringLiteral("last1h"));
    m_start = m_range->start();
    m_end = m_range->end();
    m_cursor = m_start;
    connect(m_range, &TimeRangePickerModel::applied, this, [this](qint64 start, qint64 end) {
        m_start = start;
        m_end = end;
        setPickerOpen(false);
        clearMarks();
        setCursor(start);
        emit windowChanged();
        reload();
    });
    connect(m_tree, &TreeListModel::checkedChanged, this, &SearchViewModel::reload);
    if (m_cameras) {
        for (auto signal : {&QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved})
            connect(m_cameras, signal, this, &SearchViewModel::rebuildTree);
        connect(m_cameras, &QAbstractItemModel::modelReset, this, &SearchViewModel::rebuildTree);
    }
    if (m_shell)
        connect(m_shell, &ShellViewModel::currentAreaChanged, this, [this] {
            if (active())
                reload();
            else
                setPlaying(false);
        });
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, &SearchViewModel::reload);
    if (m_commands)
        connect(m_commands, &CommandRegistry::triggered, this, &SearchViewModel::onCommand);
    rebuildTree();
}

BackendClient* SearchViewModel::client() const {
    return m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
}

bool SearchViewModel::active() const {
    return m_shell && m_shell->currentArea() == QLatin1String("search");
}

QString SearchViewModel::rangeText() const { return m_range->rangeText(); }
QString SearchViewModel::preset() const { return m_range->preset(); }

void SearchViewModel::setPickerOpen(bool open) {
    if (m_pickerOpen == open)
        return;
    m_pickerOpen = open;
    emit pickerOpenChanged();
}

void SearchViewModel::choosePreset(const QString& id) {
    m_range->choose(id);
    m_range->apply();
}

void SearchViewModel::rebuildTree() {
    if (!m_cameras)
        return;
    // Cameras searched so far stay ticked; new ones start ticked.
    const QStringList before = m_tree->checkedIds();
    const bool first = m_tree->rowCount() == 0;
    QVariantList items;
    for (int r = 0; r < m_cameras->rowCount(); ++r) {
        const QModelIndex i = m_cameras->index(r);
        const QString id = i.data(CameraModel::CameraIdRole).toString();
        bool known = false;
        for (int t = 0; t < m_tree->rowCount() && !known; ++t)
            known = m_tree->index(t, 0).data(TreeListModel::IdRole).toString() == id;
        items << QVariantMap{{"id", id},
                             {"text", i.data(CameraModel::CameraNameRole)},
                             {"icon", "video"},
                             {"checkable", true},
                             {"checked", first || !known || before.contains(id)}};
    }
    m_tree->setItems(items);
}

QString SearchViewModel::camerasText() const {
    return tr("%1 of %2").arg(m_tree->checkedIds().size()).arg(m_tree->rowCount());
}

QVariantList SearchViewModel::typeChoices() const {
    QVariantList out;
    for (const EventTypes::Group& g : EventTypes::groups()) {
        const QString id = QLatin1String(g.id);
        out << QVariantMap{{"value", id}, {"text", EventTypes::title(g)},
                           {"on", m_types.contains(id)}, {"icon", QLatin1String(g.icon)}};
    }
    return out;
}

void SearchViewModel::toggleType(const QString& type) {
    if (m_types.contains(type))
        m_types.removeAll(type);
    else
        m_types << type;
    emit typesChanged();
    reload();
}

QString SearchViewModel::emptyText() const {
    if (!m_error.isEmpty())
        return m_error;
    if (m_loading || m_lanes.rowCount() > 0)
        return {};
    if (!client() || !client()->hasSession())
        return tr("Connect to a site to search its recordings.");
    return tr("Tick one or more cameras to search.");
}

void SearchViewModel::reload() {
    const QStringList ids = m_tree->checkedIds();
    m_error.clear();
    BackendClient* c = client();
    const int generation = ++m_generation;
    if (ids.isEmpty() || !c || !c->hasSession()) {
        m_lanes.setLanes({}, m_start, m_end);
        m_loading = false;
        emit lanesChanged();
        emit clipChanged();
        return;
    }
    if (m_end - m_start > kMaxWindowMs) {
        m_error = tr("Search shows up to 7 days at a time. Choose a shorter range.");
        m_lanes.setLanes({}, m_start, m_end);
        emit lanesChanged();
        return;
    }
    m_loading = true;
    emit lanesChanged();
    if (!ids.contains(m_preview)) {
        m_preview = ids.first();
        m_lanes.setPreview(m_preview);
        emit cursorChanged();
    }

    // The lanes in the camera list's order; filled by two answers.
    auto lanes = std::make_shared<QList<SearchLanes::Lane>>();
    for (const QString& id : ids) {
        SearchLanes::Lane lane;
        lane.cameraId = id;
        lane.name = m_cameras ? m_cameras->cameraById(id).value("cameraName", id).toString() : id;
        *lanes << lane;
    }
    auto pending = std::make_shared<int>(m_types.isEmpty() ? 1 : 2);
    auto done = [this, lanes, pending, generation] {
        if (generation != m_generation || --*pending > 0)
            return;
        m_loading = false;
        m_lanes.setLanes(*lanes, m_start, m_end);
        m_lanes.setPreview(m_preview);
        emit lanesChanged();
        emit clipChanged();
    };
    auto laneOf = [lanes](const QString& id) -> SearchLanes::Lane* {
        for (auto& l : *lanes)
            if (l.cameraId == id)
                return &l;
        return nullptr;
    };

    QUrlQuery coverage;
    coverage.addQueryItem(QStringLiteral("camera_id"), ids.join(QLatin1Char(',')));
    coverage.addQueryItem(QStringLiteral("from"), rfc3339(m_start));
    coverage.addQueryItem(QStringLiteral("to"), rfc3339(m_end));
    c->get("/recordings/coverage?" + coverage.toString(QUrl::FullyEncoded), this,
           [done, laneOf](QRestReply& reply) {
               if (reply.isSuccess())
                   for (const QJsonValue& cam : QJsonDocument::fromJson(reply.readBody())["cameras"].toArray())
                       if (auto* lane = laneOf(cam["camera_id"].toString()))
                           for (const QJsonValue& span : cam["intervals"].toArray())
                               lane->spans << std::pair{parse(span["start"]), parse(span["end"])};
               done();
           });
    if (m_types.isEmpty())
        return;
    QUrlQuery events;
    events.addQueryItem(QStringLiteral("camera_id"), ids.join(QLatin1Char(',')));
    events.addQueryItem(QStringLiteral("type"), EventTypes::serverTypes(m_types).join(QLatin1Char(',')));
    events.addQueryItem(QStringLiteral("from"), rfc3339(m_start));
    events.addQueryItem(QStringLiteral("to"), rfc3339(m_end));
    events.addQueryItem(QStringLiteral("limit"), QString::number(kEventLimit));
    const qint64 start = m_start;
    const double span = double(std::max<qint64>(1, m_end - m_start));
    c->get("/events?" + events.toString(QUrl::FullyEncoded), this,
           [done, laneOf, start, span](QRestReply& reply) {
               if (reply.isSuccess())
                   for (const QJsonValue& v : QJsonDocument::fromJson(reply.readBody())["events"].toArray()) {
                       auto* lane = laneOf(v["camera_id"].toString());
                       if (!lane)
                           continue;
                       const QString group = EventTypes::groupOf(v["event_type"].toString());
                       lane->markers << QVariantMap{
                           {"fraction", std::clamp((parse(v["occurred_at"]) - start) / span, 0.0, 1.0)},
                           {"tone", group == QLatin1String("motion") ? "accent" : "warning"},
                           {"seen", v["acknowledgement"].isObject()}};
                   }
               done();
           });
}

QVariantList SearchViewModel::ticks() const {
    static const qint64 steps[] = {60'000, 120'000, 300'000, 600'000, 900'000, 1'800'000,
                                   3'600'000, 7'200'000, 10'800'000, 21'600'000, 43'200'000,
                                   86'400'000};
    const qint64 span = std::max<qint64>(1, m_end - m_start);
    qint64 step = steps[std::size(steps) - 1];
    for (qint64 s : steps)
        if (span / s <= 8) {
            step = s;
            break;
        }
    // Steps line up with the local clock, e.g. 13:10, 13:20.
    const qint64 offset = QDateTime::fromMSecsSinceEpoch(m_start).offsetFromUtc() * 1000LL;
    qint64 t = ((m_start + offset + step - 1) / step) * step - offset;
    QVariantList out;
    const bool days = step >= 86'400'000 || span > 86'400'000;
    for (; t <= m_end; t += step) {
        const QDateTime local = QDateTime::fromMSecsSinceEpoch(t);
        out << QVariantMap{{"fraction", double(t - m_start) / span},
                           {"text", days ? QLocale().toString(local, QStringLiteral("d MMM HH:mm"))
                                         : local.toString(QStringLiteral("HH:mm"))}};
    }
    return out;
}

double SearchViewModel::fractionOf(qint64 ms) const {
    const qint64 span = std::max<qint64>(1, m_end - m_start);
    return std::clamp(double(ms - m_start) / span, 0.0, 1.0);
}

qint64 SearchViewModel::msAt(double fraction) const {
    return m_start + qint64(std::clamp(fraction, 0.0, 1.0) * (m_end - m_start));
}

QString SearchViewModel::clock(qint64 ms, bool seconds) {
    const QDateTime t = QDateTime::fromMSecsSinceEpoch(ms);
    return QLocale().toString(t, seconds ? QStringLiteral("d MMM yyyy, HH:mm:ss")
                                         : QStringLiteral("HH:mm"));
}

QString SearchViewModel::cursorText() const { return clock(m_cursor, true); }

QString SearchViewModel::previewName() const {
    for (const auto& l : m_lanes.lanes())
        if (l.cameraId == m_preview)
            return l.name;
    return {};
}

void SearchViewModel::setCursor(qint64 ms) {
    m_cursor = std::clamp(ms, m_start, m_end);
    m_previewInstant.clear();
    emit previewInstantChanged();
    m_previewInstant = rfc3339(m_cursor);
    emit previewInstantChanged();
    emit cursorChanged();
}

void SearchViewModel::setPlaying(bool playing) {
    if (m_playing == playing)
        return;
    m_playing = playing;
    emit playingChanged();
}

void SearchViewModel::seekAt(double fraction, int lane) {
    if (lane >= 0 && lane < m_lanes.rowCount()) {
        m_preview = m_lanes.lanes().at(lane).cameraId;
        m_lanes.setPreview(m_preview);
    }
    setCursor(msAt(fraction));
}

void SearchViewModel::markRange(double from, double to) {
    m_in = msAt(std::min(from, to));
    m_out = msAt(std::max(from, to));
    if (m_out - m_in < 1000)
        m_out = m_in + 1000;
    emit clipChanged();
    updateCommands();
}

void SearchViewModel::markIn() {
    m_in = m_cursor;
    if (m_out > 0 && m_out <= m_in)
        m_out = 0;
    emit clipChanged();
    updateCommands();
}

void SearchViewModel::markOut() {
    m_out = m_cursor;
    if (m_in > 0 && m_in >= m_out)
        m_in = 0;
    emit clipChanged();
    updateCommands();
}

void SearchViewModel::clearMarks() {
    m_in = m_out = 0;
    emit clipChanged();
    updateCommands();
}

QString SearchViewModel::inText() const { return hasIn() ? clock(m_in, true) : QString(); }
QString SearchViewModel::outText() const { return hasOut() ? clock(m_out, true) : QString(); }

QVariantList SearchViewModel::clipCameras() const {
    QVariantList out;
    if (!hasIn() || !hasOut())
        return out;
    for (const auto& l : m_lanes.lanes()) {
        const bool covered = std::any_of(l.spans.begin(), l.spans.end(), [this](const auto& s) {
            return s.first < m_out && s.second > m_in;
        });
        if (covered)
            out << QVariantMap{{"cameraId", l.cameraId}, {"name", l.name}};
    }
    return out;
}

QString SearchViewModel::clipText() const {
    if (!hasIn() || !hasOut())
        return tr("Mark in and out on the lanes (I and O, or drag across them).");
    const int n = int(clipCameras().size());
    const QString cams = n == 1 ? tr("1 camera") : tr("%1 cameras").arg(n);
    return cams + QStringLiteral(", ") + duration(m_out - m_in);
}

bool SearchViewModel::canExport() const { return exportReason().isEmpty(); }

QString SearchViewModel::exportReason() const {
    if (!hasIn() || !hasOut())
        return tr("Mark in and out first");
    if (clipCameras().isEmpty())
        return tr("No camera has recordings in this range");
    if (!client() || !client()->permissions().contains(QStringLiteral("recordings.export")))
        return tr("Your role can't export recordings");
    return {};
}

QString SearchViewModel::exportText() const {
    const int n = int(clipCameras().size());
    return n > 1 ? tr("Export %1 files").arg(n) : tr("Export clip");
}

void SearchViewModel::exportClip() {
    if (!canExport() || !m_jobs)
        return;
    const QVariantList cams = clipCameras();
    for (const QVariant& c : cams) {
        const QVariantMap cam = c.toMap();
        m_jobs->add(cam.value("cameraId").toString(), cam.value("name").toString(), m_in, m_out);
    }
    emit toast(cams.size() == 1 ? tr("Export started. It shows under Exports in the status bar.")
                                : tr("%1 exports started. They show under Exports in the status bar.")
                                      .arg(cams.size()));
}

void SearchViewModel::updateCommands() {
    if (m_commands && active())
        m_commands->setEnabled(QStringLiteral("clip.export"), canExport(), exportReason());
}

void SearchViewModel::onCommand(const QString& id) {
    if (!active())
        return;
    if (id == QLatin1String("mark.in"))
        markIn();
    else if (id == QLatin1String("mark.out"))
        markOut();
    else if (id == QLatin1String("clip.export"))
        exportClip();
    else if (id == QLatin1String("playback.toggle"))
        togglePlay();
    else if (id == QLatin1String("seek.back"))
        setCursor(m_cursor - jumpMs());
    else if (id == QLatin1String("seek.forward"))
        setCursor(m_cursor + jumpMs());
}
