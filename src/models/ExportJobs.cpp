// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ExportJobs.h"
#include "CommandRegistry.h"
#include "ApiError.h"
#include "AppDatabase.h"
#include "BackendClient.h"
#include "SiteManager.h"
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QRestReply>
#include <QStandardPaths>
#include <QUrl>

namespace {
const QString kFolderKey = QStringLiteral("exports/folder");
}

ExportJobs::ExportJobs(SiteManager* sites, AppDatabase* db, QObject* parent)
    : QAbstractListModel(parent), m_sites(sites), m_db(db) {
    const QString fallback =
        QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + QStringLiteral("/Reeframe");
    m_folder = m_db ? m_db->preference(kFolderKey, fallback) : fallback;
    m_poll.setInterval(1000);
    connect(&m_poll, &QTimer::timeout, this, &ExportJobs::pollAll);
}

int ExportJobs::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_jobs.size());
}

QVariant ExportJobs::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_jobs.size())
        return {};
    const Job& j = m_jobs.at(index.row());
    switch (role) {
    case TitleRole: return j.title;
    case StateRole: return j.state;
    case PathRole: return j.path;
    case DetailRole:
        if (j.state == QLatin1String("exporting")) return tr("The server is cutting the clip");
        if (j.state == QLatin1String("saving")) return tr("Saving");
        if (j.state == QLatin1String("done")) return tr("Saved as %1").arg(QFileInfo(j.path).fileName());
        if (j.state == QLatin1String("failed")) return j.error;
        return tr("Waiting");
    default: return {};
    }
}

QHash<int, QByteArray> ExportJobs::roleNames() const {
    return {{TitleRole, "title"}, {DetailRole, "detail"}, {StateRole, "jobState"}, {PathRole, "path"}};
}

int ExportJobs::runningCount() const {
    int n = 0;
    for (const Job& j : m_jobs)
        n += j.state != QLatin1String("done") && j.state != QLatin1String("failed") ? 1 : 0;
    return n;
}

QString ExportJobs::summaryText() const {
    const int n = runningCount();
    if (n == 0)
        return {};
    return n == 1 ? tr("1 export running") : tr("%1 exports running").arg(n);
}

QString ExportJobs::statusText() const {
    if (runningCount() > 0)
        return summaryText();
    int failed = 0;
    for (const Job& j : m_jobs)
        failed += j.state == QLatin1String("failed") ? 1 : 0;
    if (failed > 0)
        return failed == 1 ? tr("1 export failed") : tr("%1 exports failed").arg(failed);
    const int saved = int(m_jobs.size());
    if (saved == 0)
        return {};
    return saved == 1 ? tr("1 export saved") : tr("%1 exports saved").arg(saved);
}

void ExportJobs::setPopupOpen(bool open) {
    if (m_popupOpen == open)
        return;
    m_popupOpen = open;
    emit popupOpenChanged();
}

void ExportJobs::setCommands(CommandRegistry* commands) {
    if (!commands)
        return;
    connect(commands, &CommandRegistry::triggered, this, [this](const QString& id) {
        if (id == QLatin1String("jobs.open"))
            setPopupOpen(!m_popupOpen);
    });
}

void ExportJobs::clearFinished() {
    for (int row = int(m_jobs.size()) - 1; row >= 0; --row) {
        const QString state = m_jobs.at(row).state;
        if (state == QLatin1String("done") || state == QLatin1String("failed"))
            remove(row);
    }
    if (m_jobs.isEmpty())
        setPopupOpen(false);
}

void ExportJobs::setFolder(const QString& folder) {
    if (m_folder == folder || folder.isEmpty())
        return;
    m_folder = folder;
    if (m_db)
        m_db->setPreference(kFolderKey, folder);
    emit folderChanged();
}

int ExportJobs::rowOf(const QString& id) const {
    for (int i = 0; i < m_jobs.size(); ++i)
        if (m_jobs.at(i).id == id)
            return i;
    return -1;
}

void ExportJobs::setState(int row, const QString& state, const QString& error) {
    Job& j = m_jobs[row];
    j.state = state;
    j.error = error;
    emit dataChanged(index(row), index(row));
    emit summaryChanged();
    if (state == QLatin1String("failed"))
        emit finished(tr("%1 could not be exported: %2").arg(j.title, error));
    else if (state == QLatin1String("done"))
        emit finished(tr("%1 saved.").arg(j.title));
}

QString ExportJobs::durationText(qint64 ms) {
    const qint64 secs = ms / 1000;
    if (secs < 60)
        return tr("%1 s").arg(secs);
    const qint64 mins = secs / 60;
    if (mins < 60)
        return tr("%1 min").arg(mins);
    if (mins % 60 == 0)
        return tr("%1 h").arg(mins / 60);
    return tr("%1 h %2 min").arg(mins / 60).arg(mins % 60);
}

void ExportJobs::addRange(const QString& cameraId, const QString& cameraName, const QString& fromIso,
                          const QString& toIso) {
    const QDateTime from = QDateTime::fromString(fromIso, Qt::ISODateWithMs);
    const QDateTime to = toIso.isEmpty() ? QDateTime::currentDateTime()
                                         : QDateTime::fromString(toIso, Qt::ISODateWithMs);
    if (cameraId.isEmpty() || !from.isValid() || !to.isValid() || to <= from)
        return;
    add(cameraId, cameraName.isEmpty() ? cameraId : cameraName, from.toMSecsSinceEpoch(),
        to.toMSecsSinceEpoch());
}

void ExportJobs::add(const QString& cameraId, const QString& cameraName, qint64 from, qint64 to) {
    BackendClient* c = m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
    const QDateTime start = QDateTime::fromMSecsSinceEpoch(from);
    Job job;
    job.id = QStringLiteral("local-%1").arg(QDateTime::currentMSecsSinceEpoch()) + cameraId;
    job.cameraId = cameraId;
    job.from = from;
    job.title = tr("%1, %2 (%3)")
                    .arg(cameraName, start.toLocalTime().toString(QStringLiteral("d MMM HH:mm:ss")))
                    .arg(durationText(to - from));
    job.state = QStringLiteral("waiting");
    beginInsertRows({}, 0, 0);
    m_jobs.prepend(job);
    endInsertRows();
    emit summaryChanged();
    if (!c) {
        setState(0, QStringLiteral("failed"), tr("Not connected to a site."));
        return;
    }
    const QJsonObject body{
        {"camera_id", cameraId},
        {"from", QDateTime::fromMSecsSinceEpoch(from).toUTC().toString(Qt::ISODateWithMs)},
        {"to", QDateTime::fromMSecsSinceEpoch(to).toUTC().toString(Qt::ISODateWithMs)}};
    const QString localId = job.id;
    c->post("/recordings/export", QJsonDocument(body), this, [this, localId](QRestReply& reply) {
        const int row = rowOf(localId);
        if (row < 0)
            return;
        if (!reply.isSuccess()) {
            setState(row, QStringLiteral("failed"), ApiError::fromReply(reply).text());
            return;
        }
        m_jobs[row].id = QJsonDocument::fromJson(reply.readBody())["id"].toString();
        setState(row, QStringLiteral("exporting"));
        m_poll.start();
    });
}

void ExportJobs::pollAll() {
    BackendClient* c = m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
    bool any = false;
    for (const Job& j : std::as_const(m_jobs)) {
        if (j.state != QLatin1String("exporting") || !c)
            continue;
        any = true;
        const QString id = j.id;
        c->get("/export-jobs/" + id, this, [this, id](QRestReply& reply) {
            const int row = rowOf(id);
            if (row < 0 || m_jobs.at(row).state != QLatin1String("exporting"))
                return;
            if (!reply.isSuccess())
                return; // tried again on the next tick
            const QJsonObject job = QJsonDocument::fromJson(reply.readBody()).object();
            const QString status = job["status"].toString();
            if (status == QLatin1String("failed")) {
                setState(row, QStringLiteral("failed"),
                         job["error"].toString(tr("The server could not cut the clip.")));
            } else if (status == QLatin1String("completed")) {
                m_jobs[row].url = job["download_url"].toString();
                download(row);
            }
        });
    }
    if (!any)
        m_poll.stop();
}

void ExportJobs::download(int row) {
    Job& j = m_jobs[row];
    QDir().mkpath(m_folder);
    QString name = j.title.section(QStringLiteral(" ("), 0, 0);
    name.replace(QRegularExpression(QStringLiteral("[/\\\\:,]")), QStringLiteral(" "));
    name = name.simplified() + QStringLiteral(".mp4");
    j.path = QDir(m_folder).filePath(name);
    setState(row, QStringLiteral("saving"));
    QNetworkReply* reply = m_nam.get(QNetworkRequest(QUrl(j.url)));
    const QString id = j.id;
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        reply->deleteLater();
        const int r = rowOf(id);
        if (r < 0)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            setState(r, QStringLiteral("failed"), reply->errorString());
            return;
        }
        QFile file(m_jobs.at(r).path);
        if (!file.open(QIODevice::WriteOnly)) {
            setState(r, QStringLiteral("failed"), tr("Could not write %1").arg(file.fileName()));
            return;
        }
        file.write(reply->readAll());
        setState(r, QStringLiteral("done"));
    });
}

void ExportJobs::openFolder(int row) const {
    const QString path = row >= 0 && row < m_jobs.size() && !m_jobs.at(row).path.isEmpty()
                             ? QFileInfo(m_jobs.at(row).path).absolutePath()
                             : m_folder;
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void ExportJobs::remove(int row) {
    if (row < 0 || row >= m_jobs.size())
        return;
    beginRemoveRows({}, row, row);
    m_jobs.removeAt(row);
    endRemoveRows();
    emit summaryChanged();
    if (m_jobs.isEmpty())
        setPopupOpen(false);
}
