// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "TimelineViewModel.h"
#include "CameraKey.h"
#include "TileLayoutModel.h"

#include "BackendClient.h"
#include "CameraModel.h"
#include "CommandRegistry.h"
#include "SiteFacts.h"
#include "AppPrefs.h"
#include "ShellViewModel.h"
#include "SiteManager.h"
#include "ThemeManager.h"
#include "TimelineController.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTimeZone>
#include <QPointer>
#include <QRestReply>
#include <QSet>
#include <QUrl>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr qint64 kSecond = 1000;
constexpr qint64 kMinute = 60 * kSecond;
constexpr qint64 kHour = 60 * kMinute;
constexpr qint64 kDay = 24 * kHour;

// Where "now" sits while live: near the right edge, and once it passes
// kFollowLimit the window moves so it sits at kFollowJump again. Moving in
// steps keeps the markers still between steps; only the playhead moves.
constexpr double kLiveAt = 0.97;
constexpr double kFollowLimit = 0.995;
constexpr double kFollowJump = 0.9;

constexpr double kMinTickPx = 56;
constexpr double kDragPx = 4;
constexpr double kZoomPerStep = 1.25;
// A seek this close to now is live.
constexpr qint64 kLiveEdgeMs = 2 * kSecond;
// Event navigation skips events this close to the playhead.
constexpr qint64 kEventSlackMs = 500;
// Events load in pages of kEventPageSize, at most kMaxEventPages of them.
constexpr int kEventPageSize = 200;
constexpr int kMaxEventPages = 10;
// The longest range one coverage call may ask for.
constexpr qint64 kMaxCoverageMs = 7 * kDay;

qint64 parseTime(const QJsonValue& v) {
    if (!v.isString())
        return 0;
    const QDateTime t = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
    return t.isValid() ? t.toMSecsSinceEpoch() : 0;
}

QString isoUtc(qint64 ms) {
    return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC).toString(Qt::ISODateWithMs);
}

int toneRank(const QString& tone) {
    static const QStringList order{"ok", "accent", "warning", "danger"};
    return order.indexOf(tone);
}

QColor toneColor(const QString& tone) {
    auto* theme = ThemeManager::instance();
    if (tone == QLatin1String("danger"))
        return theme->danger();
    if (tone == QLatin1String("warning"))
        return theme->warning();
    if (tone == QLatin1String("ok"))
        return theme->ok();
    return theme->accent();
}

QString timeOfDay(qint64 ms) {
    return QDateTime::fromMSecsSinceEpoch(ms).toString(QStringLiteral("HH:mm:ss"));
}

}  // namespace

TimelineViewModel::TimelineViewModel(TimelineController* controller, SiteManager* sites,
                                     CameraModel* cameras, CommandRegistry* commands,
                                     QObject* parent)
    : QObject(parent), m_controller(controller), m_sites(sites), m_cameras(cameras) {
    const qint64 t = now();
    m_playhead = t;
    m_end = t + qint64(kDefaultSpanMs * (1 - kLiveAt));
    m_start = m_end - kDefaultSpanMs;

    m_fetchDelay.setSingleShot(true);
    m_fetchDelay.setInterval(150);
    connect(&m_fetchDelay, &QTimer::timeout, this, &TimelineViewModel::fetch);
    // New recordings and events while the window shows now.
    m_refresh.setInterval(30 * 1000);
    connect(&m_refresh, &QTimer::timeout, this, [this]() {
        if (m_fetchTo >= now() - kMinute)
            fetch();
    });
    m_refresh.start();

    m_ticker.setInterval(250);
    connect(&m_ticker, &QTimer::timeout, this, [this]() { tick(m_ticker.interval()); });
    m_ticker.start();

    if (m_controller) {
        connect(m_controller, &TimelineController::isLiveChanged, this, &TimelineViewModel::onSeek);
        connect(m_controller, &TimelineController::currentInstantChanged, this,
                &TimelineViewModel::onSeek);
        for (auto signal : {&TimelineController::isPlayingChanged,
                            &TimelineController::scopeCameraIdChanged,
                            &TimelineController::speedChanged})
            connect(m_controller, signal, this, &TimelineViewModel::onControllerChanged);
    }
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, &TimelineViewModel::scheduleFetch);
    if (m_cameras) {
        connect(m_cameras, &CameraModel::countChanged, this, [this]() {
            emit stateChanged();
            scheduleFetch();
        });
        connect(m_cameras, &QAbstractItemModel::modelReset, this, [this]() { emit stateChanged(); });
    }
    if (commands)
        connect(commands, &CommandRegistry::triggered, this, &TimelineViewModel::onCommand);
    connect(ThemeManager::instance(), &ThemeManager::themeChanged, this,
            &TimelineViewModel::rebuildMarkers);
    m_jumpPicker = new DateTimePickerModel(this);
    connect(m_jumpPicker, &DateTimePickerModel::viewChanged, this,
            &TimelineViewModel::fetchRecordedDays);
    connect(m_jumpPicker, &DateTimePickerModel::accepted, this, &TimelineViewModel::jumpTo);
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, &TimelineViewModel::syncJumpZone);
    rebuildScale();
    scheduleFetch();
}

// ---------------------------------------------------------------- helpers

QList<TimelineViewModel::Span> TimelineViewModel::mergeSpans(QList<Span> spans) {
    std::sort(spans.begin(), spans.end(),
              [](const Span& a, const Span& b) { return a.start < b.start; });
    QList<Span> out;
    for (const Span& s : spans) {
        if (s.end <= s.start)
            continue;
        if (!out.isEmpty() && s.start <= out.last().end)
            out.last().end = std::max(out.last().end, s.end);
        else
            out.append(s);
    }
    return out;
}

QList<TimelineViewModel::Tick> TimelineViewModel::ticksFor(qint64 start, qint64 end,
                                                           double widthPx) {
    QList<Tick> out;
    if (end <= start || widthPx <= 0)
        return out;
    // Major step and how many parts it splits into for the minor ticks.
    struct Step {
        qint64 ms;
        int parts;
    };
    static const Step steps[] = {
        {kSecond, 2},       {5 * kSecond, 5},   {10 * kSecond, 2}, {15 * kSecond, 3},
        {30 * kSecond, 6},  {kMinute, 6},       {2 * kMinute, 4},  {5 * kMinute, 5},
        {10 * kMinute, 5},  {15 * kMinute, 3},  {30 * kMinute, 6}, {kHour, 4},
        {2 * kHour, 4},     {3 * kHour, 3},     {6 * kHour, 6},    {12 * kHour, 4},
        {kDay, 4},          {2 * kDay, 2},      {7 * kDay, 7},
    };
    const double pxPerMs = widthPx / double(end - start);
    Step step = steps[std::size(steps) - 1];
    for (const Step& s : steps) {
        if (s.ms * pxPerMs >= kMinTickPx) {
            step = s;
            break;
        }
    }
    const qint64 minor = step.ms / step.parts;
    // Ticks fall on round local times: count from the local midnight before
    // the window.
    const QDateTime startLocal = QDateTime::fromMSecsSinceEpoch(start);
    const qint64 midnight = QDateTime(startLocal.date(), QTime(0, 0)).toMSecsSinceEpoch();
    qint64 t = midnight + ((start - midnight + minor - 1) / minor) * minor;
    for (; t <= end; t += minor) {
        Tick tick;
        tick.at = t;
        tick.major = (t - midnight) % step.ms == 0;
        if (tick.major) {
            const QDateTime local = QDateTime::fromMSecsSinceEpoch(t);
            if (step.ms >= kDay)
                tick.label = local.toString(QStringLiteral("d MMM"));
            else if (local.time() == QTime(0, 0))
                tick.label = local.toString(QStringLiteral("ddd d"));
            else if (step.ms < kMinute)
                tick.label = local.toString(QStringLiteral("HH:mm:ss"));
            else
                tick.label = local.toString(QStringLiteral("HH:mm"));
        }
        out.append(tick);
    }
    return out;
}

QList<TimelineViewModel::Marker> TimelineViewModel::mergeMarkers(QList<Event> events,
                                                                 qint64 start, qint64 end,
                                                                 double widthPx,
                                                                 double minGapPx) {
    QList<Marker> out;
    if (end <= start || widthPx <= 0)
        return out;
    std::sort(events.begin(), events.end(),
              [](const Event& a, const Event& b) { return a.at < b.at; });
    const double pxPerMs = widthPx / double(end - start);
    double groupPx = 0;
    qint64 lastAt = 0;
    for (const Event& e : events) {
        if (e.at < start || e.at > end)
            continue;
        const double px = (e.at - start) * pxPerMs;
        const QString tone = toneFor(e.type);
        if (!out.isEmpty() && px - groupPx < minGapPx) {
            Marker& m = out.last();
            ++m.count;
            if (toneRank(tone) > toneRank(m.tone))
                m.tone = tone;
            lastAt = e.at;
            m.name = tr("%1 events, %2 to %3").arg(m.count).arg(timeOfDay(m.at), timeOfDay(lastAt));
            continue;
        }
        Marker m;
        m.at = e.at;
        m.x = px / widthPx;
        m.count = 1;
        m.tone = tone;
        m.name = tr("%1 at %2").arg(labelFor(e.type), timeOfDay(e.at));
        groupPx = px;
        lastAt = e.at;
        out.append(m);
    }
    return out;
}

QString TimelineViewModel::toneFor(const QString& type) {
    static const QStringList danger{"tamper_detected", "signal_lost", "camera_offline",
                                    "recording_stopped", "disk_low"};
    static const QStringList ok{"tamper_cleared", "signal_restored", "camera_online"};
    if (danger.contains(type) || type.endsWith(QLatin1String("_failed")))
        return QStringLiteral("danger");
    if (ok.contains(type))
        return QStringLiteral("ok");
    if (type.startsWith(QLatin1String("motion")))
        return QStringLiteral("accent");
    return QStringLiteral("warning");
}

QString TimelineViewModel::labelFor(const QString& type) {
    if (type.isEmpty())
        return tr("Event");
    QString text = type;
    text.replace('_', ' ');
    text[0] = text[0].toUpper();
    return text;
}

QString TimelineViewModel::speedLabel(double speed) {
    if (qFuzzyCompare(speed, 0.25))
        return QStringLiteral("¼×");
    if (qFuzzyCompare(speed, 0.5))
        return QStringLiteral("½×");
    return QStringLiteral("%1×").arg(speed);
}

QStringList TimelineViewModel::recordedDaysIn(const QJsonArray& rows) {
    QStringList days;
    for (const QJsonValue& row : rows) {
        if (row["purged_by_retention"].toBool())
            continue;
        const bool recorded =
            row["coverage_seconds"].toDouble() > 0 || !row["session_ranges"].toArray().isEmpty();
        const QString date = row["date"].toString();
        if (recorded && !date.isEmpty() && !days.contains(date))
            days << date;
    }
    days.sort();
    return days;
}

// ---------------------------------------------------------------- state

qint64 TimelineViewModel::now() const {
    return (m_nowOverride.isValid() ? m_nowOverride : QDateTime::currentDateTimeUtc())
        .toMSecsSinceEpoch();
}

double TimelineViewModel::fractionFor(qint64 ms) const {
    return m_end > m_start ? double(ms - m_start) / double(m_end - m_start) : 0;
}

qint64 TimelineViewModel::msAt(double fraction) const {
    return m_start + qint64(std::llround(fraction * double(m_end - m_start)));
}

bool TimelineViewModel::live() const { return !m_controller || m_controller->isLive(); }

bool TimelineViewModel::playing() const {
    return m_controller && !m_controller->isLive() && m_controller->isPlaying();
}

QString TimelineViewModel::speedText() const {
    return speedLabel(m_controller ? m_controller->speed() : 1);
}

bool TimelineViewModel::canSlower() const {
    return m_controller && m_controller->speed() > TimelineController::speeds().first();
}

bool TimelineViewModel::canFaster() const {
    return m_controller && m_controller->speed() < TimelineController::speeds().last();
}

bool TimelineViewModel::hasPreviousEvent() const { return neighbourEvent(-1) != nullptr; }
bool TimelineViewModel::hasNextEvent() const { return neighbourEvent(1) != nullptr; }

QString TimelineViewModel::timeText() const { return timeOfDay(m_playhead); }

QString TimelineViewModel::subText() const {
    const QString mode = live() ? tr("Live") : playing() ? tr("Playback") : tr("Paused");
    const int n = m_controller && !m_controller->scopeCameraId().isEmpty() ? 1
                                                                            : m_selected.size();
    const QString what = n == 0 ? tr("All cameras") : n == 1 ? tr("1 camera")
                                                             : tr("%1 cameras").arg(n);
    return mode + QStringLiteral(" · ") + what;
}

QString TimelineViewModel::scopeText() const {
    QStringList ids = m_selected;
    if (m_controller && !m_controller->isLive() && !m_controller->scopeCameraId().isEmpty())
        ids = {m_controller->scopeCameraId()};
    if (ids.isEmpty())
        return tr("All cameras");
    QStringList names;
    for (const QString& id : ids) {
        const QString name =
            m_cameras ? m_cameras->cameraById(id).value("cameraName").toString() : QString();
        names << (name.isEmpty() ? id : name);
    }
    if (names.size() > 2)
        return tr("%1, %2 and %3 more").arg(names.at(0), names.at(1)).arg(names.size() - 2);
    return names.join(QStringLiteral(", "));
}

QString TimelineViewModel::rangeText() const {
    const QDateTime a = QDateTime::fromMSecsSinceEpoch(m_start);
    const QDateTime b = QDateTime::fromMSecsSinceEpoch(m_end);
    const QString fmt = a.date() == b.date() ? QStringLiteral("HH:mm") : QStringLiteral("d MMM HH:mm");
    return tr("%1 to %2").arg(a.toString(fmt), b.toString(fmt));
}

QString TimelineViewModel::playheadText() const {
    return QStringLiteral("%1, %2").arg(
        live() ? tr("Live") : tr("Playback"),
        QDateTime::fromMSecsSinceEpoch(m_playhead).toString(QStringLiteral("d MMM HH:mm:ss")));
}

bool TimelineViewModel::playheadVisible() const {
    const double x = playheadX();
    return x >= 0 && x <= 1;
}

void TimelineViewModel::setScaleWidth(double px) {
    if (px <= 0 || qFuzzyCompare(px, m_width))
        return;
    m_width = px;
    rebuildScale();
}

void TimelineViewModel::setSelectedCameraIds(const QStringList& ids) {
    if (ids == m_selected)
        return;
    m_selected = ids;
    emit stateChanged();
    scheduleFetch();
}

QStringList TimelineViewModel::drivenCameraIds() const {
    if (m_controller && !m_controller->isLive() && !m_controller->scopeCameraId().isEmpty())
        return {m_controller->scopeCameraId()};
    if (!m_selected.isEmpty())
        return m_selected;
    QStringList ids;
    if (m_cameras)
        for (int row = 0; row < m_cameras->rowCount(); ++row)
            ids << m_cameras->data(m_cameras->index(row), CameraModel::CameraIdRole).toString();
    // A layout that mixes sites adds its tiles of the other sites.
    if (m_layout) {
        const QString active = m_layout->activeSiteId();
        for (int row = 0; row < m_layout->rowCount(); ++row) {
            const QModelIndex idx = m_layout->index(row, 0);
            const QString site = idx.data(TileLayoutModel::TileSiteIdRole).toString();
            const QString key = CameraKey::make(
                site, idx.data(TileLayoutModel::TileCameraIdRole).toString(), active);
            if (!site.isEmpty() && site != active && !key.isEmpty() && !ids.contains(key))
                ids << key;
        }
    }
    return ids;
}

void TimelineViewModel::setLayout(TileLayoutModel* layout) {
    m_layout = layout;
    if (layout)
        connect(layout, &TileLayoutModel::layoutChanged, this, &TimelineViewModel::refetchIfNeeded);
    refetchIfNeeded();
}

// ---------------------------------------------------------------- window

void TimelineViewModel::setWindow(qint64 start, qint64 end) {
    qint64 span = std::clamp(end - start, kMinSpanMs, kMaxSpanMs);
    // Never further into the future than a little past now.
    const qint64 latestEnd = now() + span / 10;
    if (start + span > latestEnd)
        start = latestEnd - span;
    if (start == m_start && start + span == m_end)
        return;
    m_start = start;
    m_end = start + span;
    rebuildScale();
    emit playheadChanged();
    refetchIfNeeded();
}

void TimelineViewModel::followLive() {
    if (!live() || !m_following || m_pressed)
        return;
    if (fractionFor(m_playhead) <= kFollowLimit && fractionFor(m_playhead) >= 0)
        return;
    const qint64 span = m_end - m_start;
    const qint64 start = m_playhead - qint64(span * kFollowJump);
    setWindow(start, start + span);
}

void TimelineViewModel::zoomAt(double fraction, double steps) {
    if (steps == 0)
        return;
    fraction = std::clamp(fraction, 0.0, 1.0);
    const qint64 anchor = msAt(fraction);
    const double factor = std::pow(kZoomPerStep, -steps);
    const qint64 span =
        std::clamp(qint64(std::llround((m_end - m_start) * factor)), kMinSpanMs, kMaxSpanMs);
    // While following live, zoom around now so it stays in view.
    const bool keepNow = live() && m_following;
    const qint64 pivot = keepNow ? m_playhead : anchor;
    const double at = keepNow ? kLiveAt : fraction;
    const qint64 start = pivot - qint64(span * at);
    setWindow(start, start + span);
}

void TimelineViewModel::pressAt(double px) {
    m_pressed = true;
    m_dragging = false;
    m_pressPx = px;
    m_pressStart = m_start;
}

void TimelineViewModel::moveTo(double px) {
    if (!m_pressed)
        return;
    if (!m_dragging && std::abs(px - m_pressPx) < kDragPx)
        return;
    m_dragging = true;
    m_following = false;
    const qint64 span = m_end - m_start;
    const qint64 shift = qint64((px - m_pressPx) / m_width * span);
    setWindow(m_pressStart - shift, m_pressStart - shift + span);
}

void TimelineViewModel::releaseAt(double px) {
    if (!m_pressed)
        return;
    const bool click = !m_dragging;
    m_pressed = false;
    m_dragging = false;
    if (click)
        seekToX(px / m_width);
}

// ---------------------------------------------------------------- transport

QString TimelineViewModel::scopeForSeek() const {
    if (m_controller && !m_controller->isLive() && !m_controller->scopeCameraId().isEmpty())
        return m_controller->scopeCameraId();
    return m_selected.size() == 1 ? m_selected.first() : QString();
}

void TimelineViewModel::seekToMs(qint64 ms, bool keepState) {
    if (!m_controller)
        return;
    if (ms >= now() - kLiveEdgeMs) {
        goLive();
        return;
    }
    if (keepState && !m_controller->isLive())
        m_controller->seekKeepingState(isoUtc(ms), scopeForSeek());
    else
        m_controller->seekTo(isoUtc(ms), scopeForSeek());
}

void TimelineViewModel::goLive() {
    if (!m_controller)
        return;
    m_controller->goLive();
    m_following = true;
    m_playhead = now();
    const qint64 span = m_end - m_start;
    const qint64 start = m_playhead - qint64(span * kLiveAt);
    setWindow(start, start + span);
    emit playheadChanged();
}

void TimelineViewModel::togglePlay() {
    if (!m_controller)
        return;
    if (m_controller->isLive()) {
        // Pausing live holds the picture at this moment.
        m_controller->seekTo(isoUtc(now()), scopeForSeek());
        m_controller->setPlaying(false);
        return;
    }
    m_controller->togglePlayPause();
}

void TimelineViewModel::stepFrame(int direction) {
    if (!m_controller || m_controller->isLive())
        return;
    m_controller->setPlaying(false);
    seekToMs(m_playhead + (direction < 0 ? -kFrameMs : kFrameMs), true);
}

void TimelineViewModel::seekBy(int seconds) {
    seekToMs(m_playhead + seconds * kSecond, true);
}

const TimelineViewModel::Event* TimelineViewModel::neighbourEvent(int direction) const {
    const Event* best = nullptr;
    for (auto it = m_events.cbegin(); it != m_events.cend(); ++it) {
        for (const Event& e : *it) {
            if (direction < 0 ? e.at < m_playhead - kEventSlackMs : e.at > m_playhead + kEventSlackMs) {
                if (!best || (direction < 0 ? e.at > best->at : e.at < best->at))
                    best = &e;
            }
        }
    }
    return best;
}

void TimelineViewModel::previousEvent() {
    if (const Event* e = neighbourEvent(-1))
        seekToMs(e->at, true);
}

void TimelineViewModel::nextEvent() {
    if (const Event* e = neighbourEvent(1))
        seekToMs(e->at, true);
}

void TimelineViewModel::slower() {
    if (m_controller)
        m_controller->stepSpeed(-1);
}

void TimelineViewModel::faster() {
    if (m_controller)
        m_controller->stepSpeed(1);
}

void TimelineViewModel::seekToX(double fraction) {
    seekToMs(msAt(std::clamp(fraction, 0.0, 1.0)), true);
}

void TimelineViewModel::seekToMarker(int index) {
    if (index >= 0 && index < m_markers.size())
        seekToMs(m_markers.at(index).at, true);
}

void TimelineViewModel::requestJump() { setJumpOpen(true); }

void TimelineViewModel::setJumpOpen(bool open) {
    if (open == m_jumpOpen)
        return;
    m_jumpOpen = open;
    if (open) {
        // Opens on the playhead, with nothing later than now.
        m_daysAsked.clear();
        syncJumpZone();
        m_jumpPicker->setLatest(now());
        m_jumpPicker->setNowForTest(m_nowOverride);
        m_jumpPicker->reset(live() ? now() : m_playhead);
        fetchRecordedDays();
    }
    emit jumpOpenChanged();
}

QVariantList TimelineViewModel::speeds() const {
    QVariantList out;
    const double current = m_controller ? m_controller->speed() : 1;
    for (double v : TimelineController::speeds())
        out.append(QVariantMap{{"label", speedLabel(v)}, {"value", v}, {"current", qFuzzyCompare(v, current)}});
    return out;
}

void TimelineViewModel::setSpeed(double speed) {
    if (m_controller)
        m_controller->setSpeed(speed);
}

void TimelineViewModel::jumpTo(qint64 ms) {
    ms = std::min(ms, now());
    setJumpOpen(false);
    m_following = false;
    const qint64 span = m_end - m_start;
    setWindow(ms - span / 2, ms + span / 2);
    seekToMs(ms, true);
}

void TimelineViewModel::setSiteFacts(SiteFacts* facts) {
    m_siteFacts = facts;
    if (facts)
        connect(facts, &SiteFacts::factsChanged, this, &TimelineViewModel::syncJumpZone);
    syncJumpZone();
}

void TimelineViewModel::syncJumpZone() {
    const QString site = m_sites ? m_sites->activeSiteId() : QString();
    m_jumpPicker->setTimeZone(m_siteFacts ? m_siteFacts->timeZone(site) : QString());
}

// Asked once per grid while the picker is open: one daily-summary call per
// site for the driven cameras. Days follow each camera's own zone.
void TimelineViewModel::fetchRecordedDays() {
    if (!m_jumpOpen)
        return;
    const QString range = m_jumpPicker->firstKey() + QLatin1Char('/') + m_jumpPicker->lastKey();
    const QStringList keys = drivenCameraIds();
    const QString asked = range + QLatin1Char('|') + keys.join(',');
    if (asked == m_daysAsked)
        return;
    m_daysAsked = asked;
    const int generation = ++m_daysGeneration;
    m_jumpPicker->setRecordedDays({});
    for (const auto& [site, cameras] : camerasBySite(keys)) {
        BackendClient* client = m_sites ? m_sites->clientForSite(site) : nullptr;
        if (!client || cameras.isEmpty())
            continue;
        // The range's end is not included.
        const QString to = QDate::fromString(m_jumpPicker->lastKey(), Qt::ISODate)
                               .addDays(1)
                               .toString(Qt::ISODate);
        const QString path = QStringLiteral("/recordings/daily-summary?camera_ids=%1&from=%2&to=%3")
                                 .arg(cameras.join(','), m_jumpPicker->firstKey(), to);
        client->get(path, this, [this, generation](QRestReply& reply) {
            if (generation != m_daysGeneration || !reply.isSuccess())
                return;
            const auto doc = reply.readJson();
            if (!doc || !doc->isArray())
                return;
            QStringList days = m_jumpPicker->recordedDays() + recordedDaysIn(doc->array());
            days.removeDuplicates();
            days.sort();
            m_jumpPicker->setRecordedDays(days);
        });
    }
}

QList<std::pair<QString, QStringList>>
TimelineViewModel::camerasBySite(const QStringList& keys) const {
    const QString active = m_sites ? m_sites->activeSiteId() : QString();
    QList<std::pair<QString, QStringList>> out;
    for (const QString& key : keys) {
        const QString site = CameraKey::siteOf(key, active);
        auto it = std::find_if(out.begin(), out.end(),
                               [&](const auto& p) { return p.first == site; });
        if (it == out.end())
            it = out.insert(out.end(), {site, {}});
        it->second << CameraKey::split(key).cameraId;
    }
    return out;
}

namespace {
int jumpSeconds() {
    const AppPrefs* prefs = QmlInstance<AppPrefs>::find();
    return prefs ? prefs->jumpSeconds() : 10;
}
} // namespace

void TimelineViewModel::onCommand(const QString& id) {
    // Search and Events have players of their own.
    if (auto* shell = QmlInstance<ShellViewModel>::find();
        shell && shell->currentArea() != QLatin1String("live"))
        return;
    if (id == QLatin1String("playback.toggle"))
        togglePlay();
    else if (id == QLatin1String("frame.back"))
        stepFrame(-1);
    else if (id == QLatin1String("frame.forward"))
        stepFrame(1);
    else if (id == QLatin1String("seek.back"))
        seekBy(-jumpSeconds());
    else if (id == QLatin1String("seek.forward"))
        seekBy(jumpSeconds());
    else if (id == QLatin1String("event.previous"))
        previousEvent();
    else if (id == QLatin1String("event.next"))
        nextEvent();
    else if (id == QLatin1String("speed.slower"))
        slower();
    else if (id == QLatin1String("speed.faster"))
        faster();
    else if (id == QLatin1String("time.jump"))
        requestJump();
    else if (id == QLatin1String("tile.live"))
        goLive();
}

void TimelineViewModel::onSeek() {
    if (m_controller && !m_controller->isLive()) {
        const qint64 at = parseTime(QJsonValue(m_controller->currentInstant()));
        if (at > 0) {
            m_playhead = at;
            // A seek from elsewhere, such as a recordings row, may land
            // outside the window: bring it into view.
            if (fractionFor(at) < 0 || fractionFor(at) > 1) {
                m_following = false;
                const qint64 span = m_end - m_start;
                setWindow(at - span / 2, at + span / 2);
            }
        }
    } else {
        m_playhead = now();
        m_following = true;
        followLive();
    }
    onControllerChanged();
}

void TimelineViewModel::onControllerChanged() {
    emit stateChanged();
    emit playheadChanged();
    emit eventNavChanged();
    refetchIfNeeded();
}

void TimelineViewModel::tick(int elapsedMs) {
    if (live()) {
        m_playhead = now();
        followLive();
    } else if (playing()) {
        // The playhead follows the recorded picture; with none on screen
        // (a gap, or still opening) it runs at the playback speed.
        const std::optional<qint64> video = m_controller->videoInstant();
        m_playhead = video ? *video : m_playhead + qint64(elapsedMs * m_controller->speed());
        if (m_playhead >= now()) {
            goLive();
            return;
        }
        // Playback running off the right edge turns the page.
        if (fractionFor(m_playhead) > 1 && !m_pressed) {
            const qint64 span = m_end - m_start;
            const qint64 start = m_playhead - span / 10;
            setWindow(start, start + span);
        }
    } else {
        return;
    }
    emit playheadChanged();
    emit eventNavChanged();
}

void TimelineViewModel::setNowForTest(const QDateTime& now) {
    const bool first = !m_nowOverride.isValid();
    m_nowOverride = now;
    m_ticker.stop();
    if (first && live()) {
        m_playhead = now.toMSecsSinceEpoch();
        const qint64 span = m_end - m_start;
        m_start = m_playhead - qint64(span * kLiveAt);
        m_end = m_start + span;
        rebuildScale();
        emit playheadChanged();
    }
}

void TimelineViewModel::setWindowForTest(qint64 start, qint64 end) {
    m_following = false;
    setWindow(start, end);
}

// ---------------------------------------------------------------- scale

void TimelineViewModel::rebuildScale() {
    m_ticks.clear();
    for (const Tick& t : ticksFor(m_start, m_end, m_width))
        m_ticks.append(QVariantMap{{"x", fractionFor(t.at)}, {"label", t.label}, {"major", t.major}});

    QList<Span> all;
    for (const QList<Span>& spans : std::as_const(m_recordings))
        all.append(spans);
    m_coverage.clear();
    for (const Span& s : mergeSpans(all)) {
        const qint64 a = std::max(s.start, m_start);
        const qint64 b = std::min(s.end, m_end);
        if (b <= a)
            continue;
        m_coverage.append(QVariantMap{{"x", fractionFor(a)}, {"w", fractionFor(b) - fractionFor(a)}});
    }

    QList<Event> events;
    for (const QList<Event>& list : std::as_const(m_events))
        events.append(list);
    m_markers = mergeMarkers(events, m_start, m_end, m_width);
    rebuildMarkers();
}

void TimelineViewModel::rebuildMarkers() {
    m_markerList.clear();
    for (const Marker& m : std::as_const(m_markers))
        m_markerList.append(QVariantMap{
            {"x", m.x}, {"color", toneColor(m.tone)}, {"count", m.count}, {"name", m.name}});
    emit scaleChanged();
}

// ---------------------------------------------------------------- data

void TimelineViewModel::scheduleFetch() { m_fetchDelay.start(); }

void TimelineViewModel::refetchIfNeeded() {
    const qint64 span = m_end - m_start;
    // Refetch once the window leaves what was loaded. Past now there is
    // nothing to load, and the refresh timer brings in what is new.
    const bool outside = m_start < m_fetchFrom || (m_end > m_fetchTo && m_fetchTo < now());
    const bool camerasChanged = drivenCameraIds() != m_fetchedKeys;
    const bool sourceChanged = usesDailyCoverage(span) != m_fetchedDaily;
    if (outside || camerasChanged || sourceChanged)
        scheduleFetch();
}

void TimelineViewModel::fetch() {
    // The driven cameras are camera keys (see CameraKey.h), possibly of
    // several sites: each site gets one bulk coverage call and one paged
    // events call for its own cameras, through its own client, and the band
    // merges them all.
    const QString active = m_sites ? m_sites->activeSiteId() : QString();
    const QStringList keys = drivenCameraIds();
    m_fetchedKeys = keys;
    const int generation = ++m_generation;
    const qint64 span = m_end - m_start;
    // One window of slack on each side, kept within one coverage call.
    const bool daily = usesDailyCoverage(span);
    const qint64 slack = daily ? span : std::min(span, (kMaxCoverageMs - span) / 2);
    m_fetchFrom = m_start - slack;
    m_fetchTo = m_end + slack;
    m_fetchedDaily = daily;
    // Bare ids name the active site's cameras: another active site means
    // none of the loaded data still fits. Otherwise data of cameras no
    // longer driven goes and the rest stays until replaced.
    if (active != m_fetchedSite) {
        m_recordings.clear();
        m_events.clear();
        m_fetchedSite = active;
    }
    for (const QString& key : m_recordings.keys())
        if (!keys.contains(key))
            m_recordings.remove(key);
    for (const QString& key : m_events.keys())
        if (!keys.contains(key))
            m_events.remove(key);
    rebuildScale();
    emit eventNavChanged();
    m_pendingEvents.clear();

    const QString range = QStringLiteral("from=%1&to=%2").arg(
        QString(QUrl::toPercentEncoding(isoUtc(m_fetchFrom))),
        QString(QUrl::toPercentEncoding(isoUtc(m_fetchTo))));
    for (const auto& group : camerasBySite(keys)) {
        const QString site = group.first;
        const QStringList cameras = group.second;
        BackendClient* client = m_sites ? m_sites->clientForSite(site) : nullptr;
        if (!client)
            continue;
        // With every camera of the active site driven, the camera filter is
        // left out so the request stays short on a big site.
        const bool allCameras =
            site == active && (!m_cameras || cameras.size() == m_cameras->rowCount());
        const QString cameraFilter =
            allCameras ? QString() : QStringLiteral("camera_id=%1&").arg(cameras.join(','));
        if (daily)
            fetchDailyCoverage(client, site, cameras, generation);
        else
            client->get(QStringLiteral("/recordings/coverage?%1%2").arg(cameraFilter, range), this,
                        [this, site, cameras, generation](QRestReply& reply) {
                            if (generation != m_generation || !reply.isSuccess())
                                return;
                            const auto doc = reply.readJson();
                            if (doc && doc->isObject())
                                applyCoverage(site, cameras, doc->object());
                        });
        fetchEvents(client, site, cameras, cameraFilter + range, generation, QString(),
                    kMaxEventPages);
    }
}

bool TimelineViewModel::usesDailyCoverage(qint64 span) { return span > kMaxCoverageMs; }

QString TimelineViewModel::keyFor(const QString& site, const QString& cameraId) const {
    return CameraKey::make(site, cameraId, m_sites ? m_sites->activeSiteId() : QString());
}

void TimelineViewModel::replaceRecordings(const QString& site, QHash<QString, QList<Span>> recordings) {
    const QString active = m_sites ? m_sites->activeSiteId() : QString();
    for (const QString& key : m_recordings.keys())
        if (CameraKey::siteOf(key, active) == site)
            m_recordings.remove(key);
    for (auto it = recordings.begin(); it != recordings.end(); ++it)
        m_recordings.insert(it.key(), it.value());
    rebuildScale();
}

// The merged intervals of the site's driven cameras. An unknown or deleted
// camera comes back with no intervals.
void TimelineViewModel::applyCoverage(const QString& site, const QStringList& cameras,
                                      const QJsonObject& root) {
    const QSet<QString> driven(cameras.cbegin(), cameras.cend());
    QHash<QString, QList<Span>> recordings;
    for (const QJsonValue& c : root["cameras"].toArray()) {
        const QString id = c["camera_id"].toString();
        if (!driven.contains(id))
            continue;
        QList<Span>& spans = recordings[keyFor(site, id)];
        for (const QJsonValue& v : c["intervals"].toArray()) {
            Span s{parseTime(v["start"]), parseTime(v["end"])};
            // An interval still being recorded grows until the next refresh.
            if (v["open"].toBool())
                s.end = std::max(s.end, now());
            if (s.start > 0 && s.end > s.start)
                spans.append(s);
        }
    }
    replaceRecordings(site, std::move(recordings));
}

// Past one coverage call the scale shows the recorded sessions of each day.
// Days follow each camera's own timezone, so the range asks one extra day on
// each side.
void TimelineViewModel::fetchDailyCoverage(BackendClient* client, const QString& site,
                                           const QStringList& cameras, int generation) {
    const QDate first = QDateTime::fromMSecsSinceEpoch(m_fetchFrom, QTimeZone::UTC).date().addDays(-1);
    const QDate last = QDateTime::fromMSecsSinceEpoch(m_fetchTo, QTimeZone::UTC).date().addDays(2);
    const QString path = QStringLiteral("/recordings/daily-summary?camera_ids=%1&from=%2&to=%3")
                             .arg(cameras.join(','), first.toString(Qt::ISODate),
                                  last.toString(Qt::ISODate));
    client->get(path, this, [this, site, generation](QRestReply& reply) {
        if (generation != m_generation || !reply.isSuccess())
            return;
        const auto doc = reply.readJson();
        if (!doc || !doc->isArray())
            return;
        QHash<QString, QList<Span>> recordings;
        for (const QJsonValue& row : doc->array()) {
            if (row["purged_by_retention"].toBool())
                continue;
            QList<Span>& spans = recordings[keyFor(site, row["camera_id"].toString())];
            for (const QJsonValue& v : row["session_ranges"].toArray()) {
                Span s{parseTime(v["start"]), parseTime(v["end"])};
                // The session still being recorded has no end yet.
                if (s.end == 0)
                    s.end = now();
                if (s.start > 0 && s.end > s.start)
                    spans.append(s);
            }
        }
        for (QList<Span>& spans : recordings)
            spans = mergeSpans(spans);
        replaceRecordings(site, std::move(recordings));
    });
}

// The events of the site's driven cameras from one paged call, newest first.
// Events of other cameras and system events about no camera are dropped.
void TimelineViewModel::fetchEvents(BackendClient* client, const QString& site,
                                    const QStringList& cameras, const QString& query,
                                    int generation, const QString& cursor, int pagesLeft) {
    QString path = QStringLiteral("/events?%1&limit=%2").arg(query).arg(kEventPageSize);
    if (!cursor.isEmpty())
        path += QStringLiteral("&cursor=") + QString(QUrl::toPercentEncoding(cursor));
    QPointer<BackendClient> guard(client);
    client->get(path, this, [this, guard, site, cameras, query, generation,
                             pagesLeft](QRestReply& reply) {
        if (generation != m_generation || !reply.isSuccess())
            return;
        const auto doc = reply.readJson();
        if (!doc || !doc->isObject())
            return;
        const QJsonObject root = doc->object();
        const QSet<QString> driven(cameras.cbegin(), cameras.cend());
        QHash<QString, QList<Event>>& pending = m_pendingEvents[site];
        for (const QJsonValue& v : root["events"].toArray()) {
            const QJsonObject o = v.toObject();
            const QString id = o["camera_id"].toString();
            const qint64 at = parseTime(o["occurred_at"]);
            if (at > 0 && driven.contains(id)) {
                const QString key = keyFor(site, id);
                pending[key].append({at, o["event_type"].toString(), key});
            }
        }
        const QString next = root["next_cursor"].toString();
        // Past the last page allowed the oldest events of the range stay out.
        if (!next.isEmpty() && pagesLeft > 1 && guard) {
            fetchEvents(guard, site, cameras, query, generation, next, pagesLeft - 1);
            return;
        }
        const QString active = m_sites ? m_sites->activeSiteId() : QString();
        for (const QString& key : m_events.keys())
            if (CameraKey::siteOf(key, active) == site)
                m_events.remove(key);
        const QHash<QString, QList<Event>> done = m_pendingEvents.take(site);
        for (auto it = done.cbegin(); it != done.cend(); ++it)
            m_events.insert(it.key(), it.value());
        rebuildScale();
        emit eventNavChanged();
    });
}

