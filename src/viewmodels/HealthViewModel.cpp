// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "HealthViewModel.h"
#include "ApiError.h"
#include "BackendClient.h"
#include "ShellViewModel.h"
#include "SiteManager.h"
#include "VideoSinkRegistry.h"
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QRestReply>
#include <QStandardPaths>
#include <QThread>
#include <QUrlQuery>
#include <unistd.h>

namespace {

constexpr int kHistory = 30; // 5 minutes of 10 s polls
constexpr int kLogLimit = 500;
constexpr int kMaxStreams = 32;

QString bytes(qint64 b) {
    return QLocale().formattedDataSize(b, 1, QLocale::DataSizeTraditionalFormat);
}

QString percent(double v) { return QStringLiteral("%1 %").arg(qRound(v)); }

QString uptime(qint64 secs) {
    if (secs < 3600)
        return HealthViewModel::tr("%1 min").arg(secs / 60);
    if (secs < 86400)
        return HealthViewModel::tr("%1 h %2 min").arg(secs / 3600).arg((secs % 3600) / 60);
    return HealthViewModel::tr("%1 days %2 h").arg(secs / 86400).arg((secs % 86400) / 3600);
}

QVariantList pointList(const QList<double>& values) {
    QVariantList out;
    for (double v : values)
        out << v;
    return out;
}

} // namespace

HealthViewModel::HealthViewModel(SiteManager* sites, ShellViewModel* shell, QObject* parent)
    : QObject(parent), m_sites(sites), m_shell(shell),
      m_logRows({"seq", "timeText", "levelText", "levelTone", "target", "message"}, this) {
    m_healthTimer.setInterval(10'000);
    m_followTimer.setInterval(2'000);
    connect(&m_healthTimer, &QTimer::timeout, this, &HealthViewModel::refresh);
    connect(&m_followTimer, &QTimer::timeout, this, &HealthViewModel::fetchNewLogs);
    if (m_shell) {
        connect(m_shell, &ShellViewModel::currentAreaChanged, this, &HealthViewModel::updatePolling);
        connect(m_shell, &ShellViewModel::sectionsChanged, this, [this] {
            emit sectionChanged();
            if (active() && section() == QLatin1String("logs") && !m_logsLoaded)
                reloadLogs();
        });
    }
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, [this] {
            m_health = {};
            m_history.clear();
            m_lines.clear();
            m_logsLoaded = false;
            rebuildLogs();
            emit healthChanged();
            updatePolling();
        });
}

void HealthViewModel::setIntervalsForTest(int healthMs, int followMs) {
    m_healthTimer.setInterval(healthMs);
    m_followTimer.setInterval(followMs);
}

BackendClient* HealthViewModel::client() const {
    return m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
}

bool HealthViewModel::active() const {
    return m_shell && m_shell->currentArea() == QLatin1String("health");
}

void HealthViewModel::updatePolling() {
    if (!active()) {
        m_healthTimer.stop();
        m_followTimer.stop();
        return;
    }
    refresh();
    m_healthTimer.start();
    if (section() == QLatin1String("logs") && !m_logsLoaded)
        reloadLogs();
    if (m_follow)
        m_followTimer.start();
}

QString HealthViewModel::section() const {
    const QString s = m_shell ? m_shell->section(QStringLiteral("health")) : QString();
    return s.isEmpty() ? QStringLiteral("overview") : s;
}

QVariantList HealthViewModel::sections() const {
    return {QVariantMap{{"sectionId", "overview"}, {"title", tr("Overview")}, {"icon", "layout-grid"}, {"count", -1}},
            QVariantMap{{"sectionId", "servers"}, {"title", tr("Servers")}, {"icon", "server"}, {"count", -1}},
            QVariantMap{{"sectionId", "app"}, {"title", tr("This app")}, {"icon", "device-desktop"}, {"count", -1}},
            QVariantMap{{"sectionId", "logs"}, {"title", tr("Logs")}, {"icon", "file-text"}, {"count", -1}}};
}

void HealthViewModel::push(QList<double>* points, double value) {
    points->append(value);
    while (points->size() > kHistory)
        points->removeFirst();
}

void HealthViewModel::refresh() {
    sampleApp();
    BackendClient* c = client();
    if (!c || !c->hasSession()) {
        m_error = tr("Connect to a site to see its health.");
        emit healthChanged();
        return;
    }
    c->get(QStringLiteral("/system/health"), this, [this](QRestReply& reply) {
        if (!reply.isSuccess()) {
            m_error = ApiError::fromReply(reply).text();
            emit healthChanged();
            emit currentChanged();
            return;
        }
        m_error.clear();
        m_health = QJsonDocument::fromJson(reply.readBody()).object();
        const QJsonObject storage = m_health["storage"].toObject();
        if (storage["total_bytes"].toDouble() > 0)
            push(&m_history["storage"],
                 100.0 * (1 - storage["available_bytes"].toDouble() / storage["total_bytes"].toDouble()));
        const QJsonObject memory = m_health["memory"].toObject();
        if (memory["total_bytes"].toDouble() > 0)
            push(&m_history["memory"],
                 100.0 * (1 - memory["available_bytes"].toDouble() / memory["total_bytes"].toDouble()));
        const QJsonObject process = m_health["process"].toObject();
        if (process.contains("cpu_percent"))
            push(&m_history["cpu"], process["cpu_percent"].toDouble());
        int recording = 0;
        for (const QJsonValue& cam : m_health["cameras"].toArray())
            recording += cam["recording"].toBool() ? 1 : 0;
        push(&m_history["cameras"], recording);
        emit healthChanged();
        emit currentChanged();
    });
}

void HealthViewModel::sampleApp() {
    // Linux: CPU ticks and resident memory of this process.
    QFile stat(QStringLiteral("/proc/self/stat"));
    if (stat.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> f = stat.readAll().split(')').value(1).trimmed().split(' ');
        // After the name: state is field 3, utime 14 and stime 15 (1-based).
        const qint64 ticks = f.value(11).toLongLong() + f.value(12).toLongLong();
        if (m_lastCpuTicks >= 0 && m_cpuClock.isValid() && m_cpuClock.elapsed() > 0) {
            const double secs = (ticks - m_lastCpuTicks) / double(sysconf(_SC_CLK_TCK));
            m_appCpu = 100.0 * secs / (m_cpuClock.elapsed() / 1000.0) / std::max(1, QThread::idealThreadCount());
        }
        m_lastCpuTicks = ticks;
        m_cpuClock.restart();
    }
    QFile status(QStringLiteral("/proc/self/status"));
    if (status.open(QIODevice::ReadOnly))
        for (const QByteArray& line : status.readAll().split('\n'))
            if (line.startsWith("VmRSS:"))
                m_appRss = line.mid(6).trimmed().split(' ').value(0).toLongLong() * 1024;
    push(&m_history["appCpu"], m_appCpu);
    const VideoSinkRegistry* sinks = QmlInstance<VideoSinkRegistry>::find();
    push(&m_history["streams"], sinks ? sinks->count() : 0);
}

QString HealthViewModel::statusText() const {
    if (!m_error.isEmpty() || m_health.isEmpty())
        return m_error.isEmpty() ? tr("Loading") : tr("Unknown");
    if (m_health["status"].toString() == QLatin1String("ok"))
        return tr("OK");
    if (!m_health["database"].toObject()["ok"].toBool(true))
        return tr("Degraded: the database can't be reached");
    return tr("Degraded: the recording disk is nearly full");
}

QString HealthViewModel::statusTone() const {
    if (m_health.isEmpty())
        return QStringLiteral("muted");
    return m_health["status"].toString() == QLatin1String("ok") ? QStringLiteral("ok") : QStringLiteral("danger");
}

QString HealthViewModel::summaryText() const {
    if (m_health.isEmpty())
        return m_error;
    return tr("Version %1, up %2").arg(m_health["version"].toString(), uptime(m_health["uptime_secs"].toInteger()));
}

QVariantMap HealthViewModel::card(const QString& id) const {
    QVariantMap c{{"cardId", id}, {"points", pointList(m_history.value(id))}, {"tone", "ok"}};
    if (id == QLatin1String("storage")) {
        const QJsonObject s = m_health["storage"].toObject();
        c["title"] = tr("Recording disk");
        c["icon"] = "database";
        if (s.isEmpty()) {
            c["value"] = tr("Unknown");
            c["detail"] = tr("The server doesn't report it");
            c["tone"] = "muted";
            return c;
        }
        const double total = s["total_bytes"].toDouble();
        const double free = s["available_bytes"].toDouble();
        const double used = total > 0 ? 100.0 * (1 - free / total) : 0;
        c["value"] = percent(used);
        c["detail"] = tr("%1 free of %2").arg(bytes(qint64(free)), bytes(qint64(total)));
        c["tone"] = used >= 92 ? "danger" : used >= 85 ? "warning" : "ok";
    } else if (id == QLatin1String("memory")) {
        const QJsonObject m = m_health["memory"].toObject();
        c["title"] = tr("Server memory");
        c["icon"] = "cpu";
        const double total = m["total_bytes"].toDouble();
        const double used = total > 0 ? 100.0 * (1 - m["available_bytes"].toDouble() / total) : 0;
        c["value"] = total > 0 ? percent(used) : tr("Unknown");
        c["detail"] = total > 0 ? tr("%1 of %2").arg(bytes(qint64(total - m["available_bytes"].toDouble())), bytes(qint64(total)))
                                : tr("The server doesn't report it");
        c["tone"] = total <= 0 ? "muted" : used >= 95 ? "danger" : used >= 85 ? "warning" : "ok";
    } else if (id == QLatin1String("cpu")) {
        const QJsonObject p = m_health["process"].toObject();
        c["title"] = tr("Server process");
        c["icon"] = "activity";
        c["value"] = p.isEmpty() ? tr("Unknown") : percent(p["cpu_percent"].toDouble());
        c["detail"] = p.isEmpty() ? tr("The server doesn't report it")
                                  : tr("CPU; %1 memory").arg(bytes(p["rss_bytes"].toInteger()));
        c["tone"] = p.isEmpty() ? "muted" : "ok";
    } else if (id == QLatin1String("cameras")) {
        int enabled = 0, running = 0, recording = 0;
        QStringList down;
        for (const QJsonValue& cam : m_health["cameras"].toArray()) {
            if (!cam["enabled"].toBool())
                continue;
            ++enabled;
            running += cam["running"].toBool() ? 1 : 0;
            recording += cam["recording"].toBool() ? 1 : 0;
            if (!cam["running"].toBool())
                down << cam["name"].toString();
        }
        c["title"] = tr("Recording");
        c["icon"] = "circle-dot";
        c["value"] = QStringLiteral("%1 / %2").arg(recording).arg(enabled);
        c["detail"] = down.isEmpty() ? tr("%1 of %2 cameras running").arg(running).arg(enabled)
                                     : tr("Not running: %1").arg(down.join(QStringLiteral(", ")));
        c["tone"] = !down.isEmpty() ? "danger" : recording < enabled ? "warning" : "ok";
    } else if (id == QLatin1String("database")) {
        const QJsonObject d = m_health["database"].toObject();
        const bool ok = d["ok"].toBool(true);
        c["title"] = tr("Database");
        c["icon"] = "server";
        c["value"] = ok ? tr("OK") : tr("Unreachable");
        c["detail"] = ok ? tr("Answering") : d["error"].toString();
        c["tone"] = ok ? "ok" : "danger";
    } else if (id == QLatin1String("streams")) {
        const VideoSinkRegistry* sinks = QmlInstance<VideoSinkRegistry>::find();
        c["title"] = tr("Live streams");
        c["icon"] = "video";
        c["value"] = QStringLiteral("%1 / %2").arg(sinks ? sinks->count() : 0).arg(kMaxStreams);
        c["detail"] = tr("Decoded by this app now");
    } else if (id == QLatin1String("appCpu")) {
        c["title"] = tr("This app");
        c["icon"] = "device-desktop";
        c["value"] = percent(m_appCpu);
        c["detail"] = tr("CPU of all cores; %1 memory").arg(bytes(m_appRss));
    } else if (id == QLatin1String("server")) {
        BackendClient* cl = client();
        c["title"] = m_sites ? m_sites->activeSiteName() : tr("Server");
        c["icon"] = "server";
        c["value"] = m_health.isEmpty() ? tr("Unknown") : statusText();
        c["detail"] = summaryText() + (cl ? QStringLiteral("\n") + cl->baseUrl().host() : QString());
        c["tone"] = statusTone();
    }
    return c;
}

QVariantList HealthViewModel::cards() const {
    if (m_health.isEmpty())
        return {};
    return {card("cpu"), card("memory"), card("storage"), card("streams"), card("database"), card("cameras")};
}

QVariantList HealthViewModel::serverCards() const { return {card("server")}; }

QVariantList HealthViewModel::appCards() const { return {card("appCpu"), card("streams")}; }

void HealthViewModel::setCurrentCard(const QString& id) {
    if (m_currentCard == id)
        return;
    m_currentCard = id;
    m_selectedLine = {};
    emit currentChanged();
}

QVariantMap HealthViewModel::detail() const {
    if (!m_selectedLine.isEmpty()) {
        QVariantList rows{
            QVariantMap{{"label", tr("Time")}, {"value", QLocale().toString(QDateTime::fromString(m_selectedLine["at"].toString(), Qt::ISODateWithMs).toLocalTime(), QStringLiteral("d MMM HH:mm:ss"))}},
            QVariantMap{{"label", tr("Level")}, {"value", m_selectedLine["level"].toString().toUpper()}},
            QVariantMap{{"label", tr("Module")}, {"value", m_selectedLine["target"].toString()}}};
        const QJsonObject fields = m_selectedLine["fields"].toObject();
        for (auto it = fields.begin(); it != fields.end(); ++it)
            rows << QVariantMap{{"label", it.key()}, {"value", it.value().toVariant().toString()}};
        return {{"title", tr("Log line")}, {"subtitle", m_selectedLine["message"].toString()}, {"rows", rows}};
    }
    const QVariantMap c = card(m_currentCard);
    QVariantList rows;
    QString advice;
    if (m_currentCard == QLatin1String("storage")) {
        const QJsonObject s = m_health["storage"].toObject();
        rows << QVariantMap{{"label", tr("Folder")}, {"value", s["recording_dir"].toString()}}
             << QVariantMap{{"label", tr("Free")}, {"value", bytes(s["available_bytes"].toInteger())}}
             << QVariantMap{{"label", tr("Size")}, {"value", bytes(s["total_bytes"].toInteger())}};
        advice = tr("Shorten retention on busy cameras, or give the server a bigger disk. Recording doesn't stop when the disk fills: the oldest footage is removed first.");
    } else if (m_currentCard == QLatin1String("cameras")) {
        for (const QJsonValue& cam : m_health["cameras"].toArray()) {
            if (!cam["enabled"].toBool())
                continue;
            const QString state = !cam["running"].toBool() ? tr("Not running")
                                  : cam["recording"].toBool() ? tr("Recording") : tr("Running, not recording");
            rows << QVariantMap{{"label", cam["name"].toString()}, {"value", state},
                                {"tone", !cam["running"].toBool() ? "danger" : cam["recording"].toBool() ? "ok" : "warning"}};
        }
        advice = tr("A camera that isn't running can't be reached: check its power and network, then its address in Cameras.");
    } else {
        rows << QVariantMap{{"label", c.value("title")}, {"value", c.value("value")}}
             << QVariantMap{{"label", QString()}, {"value", c.value("detail")}};
    }
    if (!m_health.isEmpty())
        rows << QVariantMap{{"label", tr("Server time zone")}, {"value", m_health["timezone"].toString(QStringLiteral("UTC"))}};
    return {{"title", c.value("title")}, {"subtitle", c.value("detail")}, {"rows", rows}, {"advice", advice}};
}

// ---------------------------------------------------------------- logs

void HealthViewModel::setLogLevel(const QString& level) {
    if (m_logLevel == level)
        return;
    m_logLevel = level;
    reloadLogs();
}

void HealthViewModel::setLogQuery(const QString& query) {
    if (m_logQuery == query)
        return;
    m_logQuery = query;
    rebuildLogs();
}

void HealthViewModel::setFollow(bool follow) {
    if (m_follow == follow)
        return;
    m_follow = follow;
    if (follow && active())
        m_followTimer.start();
    else
        m_followTimer.stop();
    emit logsChanged();
}

QString HealthViewModel::logEmptyText() const {
    if (!m_logError.isEmpty())
        return m_logError;
    if (!m_logsLoaded)
        return tr("Loading");
    return m_logRows.rowCount() == 0 ? tr("No log line matches.") : QString();
}

void HealthViewModel::reloadLogs() {
    BackendClient* c = client();
    if (!c || !c->hasSession())
        return;
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("level"), m_logLevel);
    q.addQueryItem(QStringLiteral("limit"), QString::number(kLogLimit));
    c->get("/system/logs?" + q.toString(QUrl::FullyEncoded), this, [this](QRestReply& reply) {
        m_lines.clear();
        if (!reply.isSuccess()) {
            m_logError = ApiError::fromReply(reply).text();
        } else {
            m_logError.clear();
            for (const QJsonValue& v : QJsonDocument::fromJson(reply.readBody())["lines"].toArray())
                m_lines << v.toObject();
        }
        m_logsLoaded = true;
        rebuildLogs();
    });
}

void HealthViewModel::fetchNewLogs() {
    BackendClient* c = client();
    if (!c || !c->hasSession() || !m_logsLoaded)
        return;
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("level"), m_logLevel);
    q.addQueryItem(QStringLiteral("after"),
                   QString::number(m_lines.isEmpty() ? 0 : m_lines.first()["seq"].toInteger()));
    c->get("/system/logs?" + q.toString(QUrl::FullyEncoded), this, [this](QRestReply& reply) {
        if (!reply.isSuccess())
            return;
        const QJsonArray fresh = QJsonDocument::fromJson(reply.readBody())["lines"].toArray();
        if (fresh.isEmpty())
            return;
        // Newest first, like the server's answer.
        for (int i = fresh.size() - 1; i >= 0; --i)
            m_lines.prepend(fresh.at(i).toObject());
        while (m_lines.size() > 2000)
            m_lines.removeLast();
        rebuildLogs();
    });
}

void HealthViewModel::rebuildLogs() {
    QList<QVariantMap> rows;
    for (const QJsonObject& l : std::as_const(m_lines)) {
        const QString message = l["message"].toString();
        const QString target = l["target"].toString();
        if (!m_logQuery.isEmpty() && !message.contains(m_logQuery, Qt::CaseInsensitive) &&
            !target.contains(m_logQuery, Qt::CaseInsensitive))
            continue;
        const QString level = l["level"].toString();
        rows << QVariantMap{
            {"seq", l["seq"].toInteger()},
            {"timeText", QDateTime::fromString(l["at"].toString(), Qt::ISODateWithMs).toLocalTime().toString(QStringLiteral("HH:mm:ss"))},
            {"levelText", level.toUpper()},
            {"levelTone", level == QLatin1String("error") ? "danger" : level == QLatin1String("warn") ? "warning" : "muted"},
            {"target", target},
            {"message", message}};
    }
    m_logRows.setRows(rows);
    emit logsChanged();
}

void HealthViewModel::selectLog(int row) {
    m_selectedLine = {};
    if (row >= 0 && row < m_logRows.rowCount()) {
        const qint64 seq = m_logRows.rows().at(row).value("seq").toLongLong();
        for (const QJsonObject& l : std::as_const(m_lines))
            if (l["seq"].toInteger() == seq)
                m_selectedLine = l;
    }
    emit currentChanged();
}

QString HealthViewModel::logText() const {
    QStringList out;
    for (const QVariantMap& r : m_logRows.rows())
        out << QStringLiteral("%1  %2  %3  %4").arg(r.value("timeText").toString(), r.value("levelText").toString().leftJustified(5),
                                                     r.value("target").toString(), r.value("message").toString());
    return out.join(QLatin1Char('\n'));
}

void HealthViewModel::copyLog() {
    QGuiApplication::clipboard()->setText(logText());
    emit toast(tr("%n log lines copied.", nullptr, m_logRows.rowCount()));
}

void HealthViewModel::saveLog() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    QDir().mkpath(dir);
    const QString path = QDir(dir).filePath(
        QStringLiteral("reeframe-server-log-%1.txt").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        emit toast(tr("Could not write %1").arg(path));
        return;
    }
    file.write(logText().toUtf8());
    emit toast(tr("Log saved as %1").arg(path));
}
