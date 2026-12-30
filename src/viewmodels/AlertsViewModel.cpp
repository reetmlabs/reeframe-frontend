// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AlertsViewModel.h"
#include "AppPrefs.h"
#include "BackendClient.h"
#include "CameraModel.h"
#include "CommandRegistry.h"
#include "EventTypes.h"
#include "EventsViewModel.h"
#include "ShellViewModel.h"
#include "SiteManager.h"
#include "ToastHub.h"

#include <QApplication>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRestReply>
#include <QUrlQuery>
#include <QWindow>

AlertsViewModel::AlertsViewModel(SiteManager* sites, CameraModel* cameras, AppPrefs* prefs, ToastHub* toasts,
                                 CommandRegistry* commands, QObject* parent)
    : QObject(parent), m_sites(sites), m_cameras(cameras), m_prefs(prefs), m_toasts(toasts) {
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, &AlertsViewModel::refresh);
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, &AlertsViewModel::watchClient);
    if (commands)
        connect(commands, &CommandRegistry::triggered, this, [this](const QString& id) {
            if (id == QLatin1String("alerts.open"))
                open();
        });
    watchClient();
}

void AlertsViewModel::setEvents(EventsViewModel* events, ShellViewModel* shell) {
    m_events = events;
    m_shell = shell;
    if (m_toasts)
        connect(m_toasts, &ToastHub::playRequested, this, [this](const QVariant& payload) {
            const QVariantMap event = payload.toMap();
            if (event.contains(QStringLiteral("id")) && m_events)
                m_events->showEvent(event);
            else
                open();
        });
    // Acknowledging in Events lowers the count at once.
    if (m_events)
        connect(m_events, &EventsViewModel::countChanged, this, &AlertsViewModel::refresh);
}

BackendClient* AlertsViewModel::client() const {
    return m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
}

QString AlertsViewModel::text() const {
    if (m_count == 0)
        return {};
    return m_more ? tr("%1+ need attention").arg(m_count)
                  : m_count == 1 ? tr("1 needs attention") : tr("%1 need attention").arg(m_count);
}

void AlertsViewModel::watchClient() {
    BackendClient* c = client();
    if (c != m_client) {
        if (m_client)
            disconnect(m_client, nullptr, this, nullptr);
        m_client = c;
        if (m_client)
            connect(m_client, &BackendClient::sessionChanged, this, &AlertsViewModel::refresh);
    }
    ++m_generation;
    m_seen.clear();
    m_seeded = false;
    m_count = 0;
    m_more = false;
    emit changed();
    m_poll.start();
    refresh();
}

void AlertsViewModel::refresh() {
    BackendClient* c = client();
    if (!c || !c->hasSession() || !c->permissions().contains(QStringLiteral("events.read"))) {
        if (m_count) {
            m_count = 0;
            emit changed();
        }
        return;
    }
    QUrlQuery q;
    const QDateTime midnight(QDate::currentDate(), QTime(0, 0));
    q.addQueryItem(QStringLiteral("from"), midnight.toUTC().toString(Qt::ISODateWithMs));
    q.addQueryItem(QStringLiteral("acknowledged"), QStringLiteral("false"));
    q.addQueryItem(QStringLiteral("limit"), QString::number(kLimit));
    const int generation = m_generation;
    c->get(QStringLiteral("/events?") + q.toString(QUrl::FullyEncoded), this,
           [this, generation](QRestReply& reply) {
               if (generation != m_generation || !reply.isSuccess())
                   return;
               const QJsonObject page = QJsonDocument::fromJson(reply.readBody()).object();
               const QJsonArray events = page["events"].toArray();
               QList<QJsonObject> fresh;
               for (const QJsonValue& v : events) {
                   const QJsonObject e = v.toObject();
                   const QString id = e["id"].toString();
                   if (!m_seen.contains(id)) {
                       m_seen.insert(id);
                       if (m_seeded)
                           fresh << e;
                   }
               }
               // What was there at start isn't news.
               m_seeded = true;
               const int count = int(events.size());
               const bool more = page["next_cursor"].isString();
               if (count != m_count || more != m_more) {
                   m_count = count;
                   m_more = more;
                   emit changed();
               }
               announce(fresh);
           });
}

QString AlertsViewModel::sourceOf(const QJsonObject& e) const {
    const QString cameraId = e["camera_id"].toString();
    if (!cameraId.isEmpty() && m_cameras) {
        const QString name = m_cameras->cameraById(cameraId).value("cameraName").toString();
        if (!name.isEmpty())
            return name;
    }
    const QJsonObject subject = e["subject"].toObject();
    return subject["name"].isString() ? subject["name"].toString() : QString();
}

void AlertsViewModel::announce(const QList<QJsonObject>& fresh) {
    QList<QJsonObject> chosen;
    const QStringList types = m_prefs ? m_prefs->notifyTypes() : EventTypes::allIds();
    for (const QJsonObject& e : fresh)
        if (types.contains(EventTypes::groupOf(e["event_type"].toString())))
            chosen << e;
    if (chosen.isEmpty())
        return;
    // Oldest first, so the newest ends at the bottom of the stack.
    std::reverse(chosen.begin(), chosen.end());
    const bool hidden = m_window && !m_window->isVisible();
    if (m_prefs && m_prefs->notifySound())
        QApplication::beep();
    auto titleOf = [this](const QJsonObject& e) {
        const QString source = sourceOf(e);
        const QString what = EventList::titleOf(e);
        return source.isEmpty() ? what : tr("%1 on %2").arg(what, source);
    };
    if (hidden) {
        if (m_prefs && !m_prefs->notifyDesktop())
            return;
        if (chosen.size() == 1)
            emit desktopNotify(titleOf(chosen.first()), EventList::timeText(chosen.first(), false));
        else
            emit desktopNotify(tr("%1 new events").arg(chosen.size()), titleOf(chosen.last()));
        return;
    }
    if (!m_toasts)
        return;
    if (chosen.size() > ToastHub::kMax) {
        // Its Show opens Needs attention (no event in the payload).
        m_toasts->showAlert(tr("%1 new events need attention").arg(chosen.size()), {}, QVariantMap{}, tr("Show"));
        return;
    }
    for (const QJsonObject& e : std::as_const(chosen))
        m_toasts->showAlert(titleOf(e), EventList::timeText(e, false), e.toVariantMap());
}

void AlertsViewModel::open() {
    if (m_shell)
        m_shell->setCurrentArea(QStringLiteral("events"));
    if (m_events)
        m_events->setView(0);
}
