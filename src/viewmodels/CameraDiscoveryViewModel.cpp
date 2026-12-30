// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "CameraDiscoveryViewModel.h"
#include "ApiError.h"
#include "BackendClient.h"
#include "CameraModel.h"
#include "QmlInstance.h"
#include "SiteManager.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRestReply>
#include <QUrl>

namespace {

// "onvif://www.onvif.org/name/Dome%204MP" gives "Dome 4MP".
QString scopeValue(const QJsonArray& scopes, const QString& key) {
    const QString prefix = QStringLiteral("onvif://www.onvif.org/") + key + QLatin1Char('/');
    for (const QJsonValue& s : scopes)
        if (s.toString().startsWith(prefix))
            return QUrl::fromPercentEncoding(s.toString().mid(prefix.size()).toUtf8()).replace('_', ' ');
    return {};
}

bool isRtsp(const QString& url) {
    const QUrl u(url.trimmed());
    return u.isValid() && (u.scheme() == QLatin1String("rtsp") || u.scheme() == QLatin1String("rtsps")) &&
           !u.host().isEmpty();
}

} // namespace

CameraDiscoveryViewModel::CameraDiscoveryViewModel(QObject* parent) : QAbstractListModel(parent) {
    setServices(QmlInstance<SiteManager>::find(), QmlInstance<CameraModel>::find());
}

void CameraDiscoveryViewModel::setServices(SiteManager* sites, CameraModel* cameras) {
    m_sites = sites;
    m_cameras = cameras;
}

BackendClient* CameraDiscoveryViewModel::client() const {
    return m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
}

int CameraDiscoveryViewModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_devices.size());
}

QVariant CameraDiscoveryViewModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_devices.size())
        return {};
    const Device& d = m_devices.at(index.row());
    switch (role) {
    case NameRole: return d.name;
    case HostRole: return d.host;
    case CheckedRole: return d.checked;
    case CheckableRole: return d.state == QLatin1String("ready") || d.state == QLatin1String("failed");
    case StateTextRole:
        if (d.state == QLatin1String("added")) return tr("Already added as %1").arg(d.existing);
        if (d.state == QLatin1String("adding")) return tr("Adding");
        if (d.state == QLatin1String("done")) return tr("Added");
        if (d.state == QLatin1String("failed")) return d.error;
        return tr("Ready");
    case StateToneRole:
        if (d.state == QLatin1String("failed")) return QStringLiteral("danger");
        if (d.state == QLatin1String("done")) return QStringLiteral("ok");
        return QStringLiteral("muted");
    default: return {};
    }
}

QHash<int, QByteArray> CameraDiscoveryViewModel::roleNames() const {
    return {{NameRole, "name"}, {HostRole, "host"}, {CheckedRole, "ticked"},
            {CheckableRole, "tickable"}, {StateTextRole, "stateText"}, {StateToneRole, "stateTone"}};
}

void CameraDiscoveryViewModel::setMode(int mode) {
    if (m_mode == mode)
        return;
    m_mode = mode;
    m_error.clear();
    emit stateChanged();
}

void CameraDiscoveryViewModel::setUsername(const QString& v) {
    if (m_username != v) { m_username = v; emit stateChanged(); }
}
void CameraDiscoveryViewModel::setPassword(const QString& v) {
    if (m_password != v) { m_password = v; emit stateChanged(); }
}
void CameraDiscoveryViewModel::setManualName(const QString& v) {
    if (m_manualName != v) { m_manualName = v; emit stateChanged(); }
}
void CameraDiscoveryViewModel::setManualUrl(const QString& v) {
    if (m_manualUrl != v) { m_manualUrl = v; emit stateChanged(); }
}
void CameraDiscoveryViewModel::setManualSubUrl(const QString& v) {
    if (m_manualSubUrl != v) { m_manualSubUrl = v; emit stateChanged(); }
}

QString CameraDiscoveryViewModel::foundText() const {
    if (m_scanning)
        return tr("Looking for cameras");
    if (m_devices.isEmpty())
        return tr("No cameras found");
    return m_devices.size() == 1 ? tr("1 camera found") : tr("%1 cameras found").arg(m_devices.size());
}

int CameraDiscoveryViewModel::checkedCount() const {
    int n = 0;
    for (const Device& d : m_devices)
        n += d.checked ? 1 : 0;
    return n;
}

QString CameraDiscoveryViewModel::addText() const {
    if (m_mode == 1)
        return tr("Add camera");
    const int n = checkedCount();
    return n == 1 ? tr("Add 1 camera") : n > 1 ? tr("Add %1 cameras").arg(n) : tr("Add cameras");
}

QString CameraDiscoveryViewModel::manualUrlError() const {
    return m_manualUrl.isEmpty() || isRtsp(m_manualUrl) ? QString()
                                                        : tr("Enter an RTSP address, e.g. rtsp://192.168.1.20/main");
}

bool CameraDiscoveryViewModel::canAdd() const {
    if (busy() || !client())
        return false;
    if (m_mode == 1)
        return !m_manualName.trimmed().isEmpty() && isRtsp(m_manualUrl) &&
               (m_manualSubUrl.trimmed().isEmpty() || isRtsp(m_manualSubUrl));
    return checkedCount() > 0;
}

QString CameraDiscoveryViewModel::existingCameraAt(const QString& host) const {
    if (!m_cameras || host.isEmpty())
        return {};
    for (int r = 0; r < m_cameras->rowCount(); ++r) {
        const QModelIndex i = m_cameras->index(r);
        if (QUrl(i.data(CameraModel::CameraRtspUrlRole).toString()).host() == host)
            return i.data(CameraModel::CameraNameRole).toString();
    }
    return {};
}

void CameraDiscoveryViewModel::start() {
    m_mode = 0;
    m_error.clear();
    m_manualName.clear();
    m_manualUrl.clear();
    m_manualSubUrl.clear();
    m_password.clear();
    scan();
}

void CameraDiscoveryViewModel::scan() {
    BackendClient* c = client();
    if (!c || m_adding)
        return;
    beginResetModel();
    m_devices.clear();
    endResetModel();
    m_scanning = true;
    m_error.clear();
    emit stateChanged();
    c->post("/discovery/onvif/probe", QJsonDocument(QJsonObject{}), this, [this](QRestReply& reply) {
        m_scanning = false;
        if (!reply.isSuccess()) {
            m_error = ApiError::fromReply(reply).text();
            emit stateChanged();
            return;
        }
        QList<Device> found;
        for (const QJsonValue& v : QJsonDocument::fromJson(reply.readBody()).array()) {
            const QJsonObject o = v.toObject();
            const QJsonArray scopes = o["scopes"].toArray();
            Device d;
            d.xaddr = o["xaddr"].toString();
            d.host = QUrl(d.xaddr).host();
            const QString hardware = scopeValue(scopes, QStringLiteral("hardware"));
            const QString name = scopeValue(scopes, QStringLiteral("name"));
            d.name = !name.isEmpty() ? name : !hardware.isEmpty() ? hardware : d.host;
            d.existing = existingCameraAt(d.host);
            d.state = d.existing.isEmpty() ? QStringLiteral("ready") : QStringLiteral("added");
            d.checked = d.existing.isEmpty();
            found << d;
        }
        beginResetModel();
        m_devices = found;
        endResetModel();
        emit stateChanged();
    });
}

void CameraDiscoveryViewModel::toggle(int row) {
    if (row < 0 || row >= m_devices.size() || m_adding)
        return;
    Device& d = m_devices[row];
    if (d.state != QLatin1String("ready") && d.state != QLatin1String("failed"))
        return;
    d.checked = !d.checked;
    changed(row);
}

void CameraDiscoveryViewModel::changed(int row) {
    emit dataChanged(index(row), index(row));
    emit stateChanged();
}

void CameraDiscoveryViewModel::add() {
    if (!canAdd())
        return;
    m_error.clear();
    m_added = 0;
    m_adding = true;
    emit stateChanged();
    if (m_mode == 1) {
        createCamera(-1, m_manualName.trimmed(), m_manualUrl.trimmed(), m_manualSubUrl.trimmed());
        return;
    }
    for (int r = 0; r < m_devices.size(); ++r)
        if (m_devices.at(r).checked) {
            m_devices[r].state = QStringLiteral("adding");
            changed(r);
        }
    addNext();
}

void CameraDiscoveryViewModel::addNext() {
    int row = -1;
    for (int r = 0; r < m_devices.size() && row < 0; ++r)
        if (m_devices.at(r).state == QLatin1String("adding"))
            row = r;
    BackendClient* c = client();
    if (row < 0 || !c) {
        finishAdding();
        return;
    }
    QJsonObject body{{"xaddr", m_devices.at(row).xaddr}};
    if (!m_username.isEmpty())
        body["username"] = m_username;
    if (!m_password.isEmpty())
        body["password"] = m_password;
    c->post("/discovery/onvif/resolve", QJsonDocument(body), this, [this, row](QRestReply& reply) {
        if (row >= m_devices.size())
            return;
        if (!reply.isSuccess()) {
            m_devices[row].state = QStringLiteral("failed");
            m_devices[row].error = ApiError::fromReply(reply).text();
            changed(row);
            addNext();
            return;
        }
        const QJsonObject streams = QJsonDocument::fromJson(reply.readBody()).object();
        createCamera(row, m_devices.at(row).name, streams["main_rtsp_url"].toString(),
                     streams["sub_rtsp_url"].toString());
    });
}

void CameraDiscoveryViewModel::createCamera(int row, const QString& name, const QString& main,
                                            const QString& sub) {
    BackendClient* c = client();
    if (!c) {
        finishAdding();
        return;
    }
    QJsonObject body{{"name", name}, {"rtsp_url", main}, {"enabled", true}};
    if (!sub.isEmpty())
        body["sub_rtsp_url"] = sub;
    if (!m_username.isEmpty())
        body["username"] = m_username;
    if (!m_password.isEmpty())
        body["password"] = m_password;
    c->post("/cameras", QJsonDocument(body), this, [this, row](QRestReply& reply) {
        const bool ok = reply.isSuccess();
        const QString error = ok ? QString() : ApiError::fromReply(reply).text();
        if (row < 0) {
            if (ok)
                ++m_added;
            else
                m_error = error;
            finishAdding();
            return;
        }
        if (row >= m_devices.size())
            return;
        m_devices[row].state = ok ? QStringLiteral("done") : QStringLiteral("failed");
        m_devices[row].error = error;
        m_devices[row].checked = !ok;
        m_added += ok ? 1 : 0;
        changed(row);
        addNext();
    });
}

void CameraDiscoveryViewModel::finishAdding() {
    m_adding = false;
    if (m_cameras && m_added > 0)
        m_cameras->refresh();
    bool failed = !m_error.isEmpty();
    for (const Device& d : std::as_const(m_devices))
        failed = failed || d.state == QLatin1String("failed");
    if (failed && m_error.isEmpty())
        m_error = tr("Some cameras were not added. Check the login and try again.");
    emit stateChanged();
    if (!failed && m_added > 0)
        emit finished(m_added == 1 ? tr("Camera added.") : tr("%1 cameras added.").arg(m_added));
}
