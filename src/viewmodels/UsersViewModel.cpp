// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "UsersViewModel.h"
#include "ApiError.h"
#include "BackendClient.h"
#include "CommandRegistry.h"
#include "ShellViewModel.h"
#include "SiteManager.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRestReply>
#include <QUrl>

namespace {

const QStringList kRoleOrder{"viewer", "operator", "auditor", "admin"};

QString titleCase(QString s) {
    if (!s.isEmpty())
        s[0] = s[0].toUpper();
    return s;
}

QString dateText(const QString& rfc3339) {
    const QDateTime t = QDateTime::fromString(rfc3339, Qt::ISODateWithMs).toLocalTime();
    return t.isValid() ? QLocale().toString(t.date(), QLocale::ShortFormat) : QString();
}

} // namespace

// ---------------------------------------------------------------- MapRows

MapRows::MapRows(const QList<QByteArray>& roles, QObject* parent)
    : QAbstractListModel(parent), m_roles(roles) {}

int MapRows::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant MapRows::data(const QModelIndex& index, int role) const {
    const int r = role - Qt::UserRole - 1;
    if (!index.isValid() || index.row() >= m_rows.size() || r < 0 || r >= m_roles.size())
        return {};
    return m_rows.at(index.row()).value(QString::fromLatin1(m_roles.at(r)));
}

QHash<int, QByteArray> MapRows::roleNames() const {
    QHash<int, QByteArray> names;
    for (int i = 0; i < m_roles.size(); ++i)
        names[Qt::UserRole + 1 + i] = m_roles.at(i);
    return names;
}

void MapRows::setRows(const QList<QVariantMap>& rows) {
    beginResetModel();
    m_rows = rows;
    endResetModel();
}

// ---------------------------------------------------------------- view model

UsersViewModel::UsersViewModel(SiteManager* sites, ShellViewModel* shell, CommandRegistry* commands,
                               QObject* parent)
    : QObject(parent), m_sites(sites), m_shell(shell), m_commands(commands),
      m_userRows({"userId", "username", "roleText", "statusText", "statusTone", "createdText"}, this),
      m_matrix({"permission", "permissionText", "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7"}, this) {
    if (m_shell) {
        connect(m_shell, &ShellViewModel::currentAreaChanged, this, [this] {
            if (active())
                reload();
            updateCommands();
        });
        connect(m_shell, &ShellViewModel::sectionsChanged, this, &UsersViewModel::sectionChanged);
    }
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, [this] {
            m_users = {};
            m_roles = {};
            m_currentId.clear();
            m_loaded = false;
            rebuildUsers();
            rebuildMatrix();
            if (active())
                reload();
        });
    if (m_commands)
        connect(m_commands, &CommandRegistry::triggered, this, &UsersViewModel::onCommand);
    connect(this, &UsersViewModel::currentChanged, this, &UsersViewModel::updateCommands);
    connect(this, &UsersViewModel::listsChanged, this, &UsersViewModel::updateCommands);
    connect(this, &UsersViewModel::sectionChanged, this, &UsersViewModel::updateCommands);
}

void UsersViewModel::updateCommands() {
    if (!m_commands || !active())
        return;
    const bool users = section() == QLatin1String("users");
    m_commands->setEnabled(QStringLiteral("item.add"),
                           canManage() && (users || section() == QLatin1String("roles")), manageReason());
    m_commands->setEnabled(QStringLiteral("item.delete"),
                           canManage() && users && !m_currentId.isEmpty() && !currentIsMe(),
                           !canManage() ? manageReason()
                           : currentIsMe() ? tr("You can't delete yourself")
                                           : tr("Select a user first"));
}

BackendClient* UsersViewModel::client() const {
    return m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
}

bool UsersViewModel::active() const {
    return m_shell && m_shell->currentArea() == QLatin1String("users");
}

QString UsersViewModel::section() const {
    const QString s = m_shell ? m_shell->section(QStringLiteral("users")) : QString();
    return s.isEmpty() ? QStringLiteral("users") : s;
}

QVariantList UsersViewModel::sections() const {
    return {
        QVariantMap{{"sectionId", "users"}, {"title", tr("Users")}, {"icon", "users"},
                    {"count", m_loaded ? int(m_users.size()) : -1}},
        QVariantMap{{"sectionId", "roles"}, {"title", tr("Roles")}, {"icon", "id-badge"},
                    {"count", m_loaded ? int(m_roles.size()) : -1}},
        QVariantMap{{"sectionId", "signin"}, {"title", tr("Sign-in")}, {"icon", "login"}, {"count", -1}},
        QVariantMap{{"sectionId", "directory"}, {"title", tr("Directory")}, {"heading", true}, {"count", -1}},
        QVariantMap{{"sectionId", "ldap"}, {"title", tr("LDAP")}, {"icon", "sitemap"}, {"count", -1}},
        QVariantMap{{"sectionId", "saml"}, {"title", tr("SAML")}, {"icon", "key"}, {"count", -1}},
        QVariantMap{{"sectionId", "scim"}, {"title", tr("SCIM")}, {"icon", "refresh"}, {"count", -1}},
        QVariantMap{{"sectionId", "mfa"}, {"title", tr("Enforced MFA")}, {"icon", "shield-check"}, {"count", -1}},
    };
}

QVariantMap UsersViewModel::pageText() const {
    const QString s = section();
    if (s == QLatin1String("signin"))
        return {{"title", tr("Sign-in with an identity provider")},
                {"message", tr("Let people sign in with an OpenID Connect provider and map its groups to roles. This server doesn't offer it yet; local users sign in with a username and password.")}};
    if (s == QLatin1String("ldap"))
        return {{"title", tr("LDAP")},
                {"message", tr("Sign in with accounts from an LDAP or Active Directory server. This server doesn't offer it yet.")}};
    if (s == QLatin1String("saml"))
        return {{"title", tr("SAML")},
                {"message", tr("Single sign-on through a SAML identity provider. This server doesn't offer it yet.")}};
    if (s == QLatin1String("scim"))
        return {{"title", tr("SCIM")},
                {"message", tr("Users and groups kept in step from your identity provider. This server doesn't offer it yet.")}};
    if (s == QLatin1String("mfa"))
        return {{"title", tr("Enforced MFA")},
                {"message", tr("Require a second factor at sign-in for everyone or for some roles. This server doesn't offer it yet.")}};
    return {};
}

QString UsersViewModel::scopeText() const {
    const QString site = m_sites ? m_sites->activeSiteName() : QString();
    if (m_sites && !m_sites->activeSiteCoordinatorUrl().isEmpty())
        return tr("Local users of site %1. People who sign in through the Coordinator are managed on the Coordinator.").arg(site);
    return tr("Local users of site %1.").arg(site);
}

bool UsersViewModel::canManage() const {
    BackendClient* c = client();
    return c && c->permissions().contains(QStringLiteral("users.manage"));
}

QString UsersViewModel::manageReason() const {
    return canManage() ? QString() : tr("Your role can't change users");
}

QString UsersViewModel::addText() const {
    return section() == QLatin1String("roles") ? tr("Add role") : tr("Add user");
}

QString UsersViewModel::emptyText() const {
    if (!m_error.isEmpty())
        return m_error;
    if (!m_loaded)
        return client() && client()->hasSession() ? tr("Loading") : tr("Connect to a site to see its users.");
    return m_userRows.rowCount() == 0 ? tr("No user matches \"%1\".").arg(m_query) : QString();
}

void UsersViewModel::setQuery(const QString& query) {
    if (m_query == query)
        return;
    m_query = query;
    rebuildUsers();
}

void UsersViewModel::reload() {
    BackendClient* c = client();
    if (!c || !c->hasSession())
        return;
    c->get(QStringLiteral("/auth/me"), this, [this](QRestReply& reply) {
        if (reply.isSuccess())
            m_me = QJsonDocument::fromJson(reply.readBody())["id"].toString();
    });
    c->get(QStringLiteral("/users"), this, [this](QRestReply& reply) {
        if (!reply.isSuccess()) {
            m_error = ApiError::fromReply(reply).text();
            m_loaded = false;
        } else {
            m_error.clear();
            m_users = QJsonDocument::fromJson(reply.readBody()).array();
            m_loaded = true;
        }
        rebuildUsers();
        loadCurrent();
    });
    c->get(QStringLiteral("/roles"), this, [this](QRestReply& reply) {
        if (reply.isSuccess())
            m_roles = QJsonDocument::fromJson(reply.readBody()).array();
        rebuildMatrix();
    });
}

void UsersViewModel::rebuildUsers() {
    QList<QVariantMap> rows;
    for (const QJsonValue& v : std::as_const(m_users)) {
        const QJsonObject u = v.toObject();
        const QString name = u["username"].toString();
        if (!m_query.isEmpty() && !name.contains(m_query, Qt::CaseInsensitive))
            continue;
        const bool enabled = u["enabled"].toBool(true);
        rows << QVariantMap{{"userId", u["id"].toString()},
                            {"username", name},
                            {"roleText", titleCase(u["role"].toString())},
                            {"statusText", enabled ? tr("Active") : tr("Disabled")},
                            {"statusTone", enabled ? "ok" : "muted"},
                            {"createdText", dateText(u["created_at"].toString())}};
    }
    m_userRows.setRows(rows);
    emit listsChanged();
}

QJsonObject UsersViewModel::roleById(const QString& id) const {
    for (const QJsonValue& r : m_roles)
        if (r["id"].toString() == id)
            return r.toObject();
    return {};
}

QJsonObject UsersViewModel::userById(const QString& id) const {
    for (const QJsonValue& u : m_users)
        if (u["id"].toString() == id)
            return u.toObject();
    return {};
}

void UsersViewModel::rebuildMatrix() {
    // Built-in roles from least to most, then custom ones.
    QJsonArray roles;
    for (const QString& id : kRoleOrder)
        if (!roleById(id).isEmpty())
            roles.append(roleById(id));
    for (const QJsonValue& r : std::as_const(m_roles))
        if (!kRoleOrder.contains(r["id"].toString()))
            roles.append(r);
    m_roles = roles;
    QStringList permissions;
    for (const QJsonValue& r : std::as_const(m_roles))
        for (const QJsonValue& p : r["permissions"].toArray())
            if (!permissions.contains(p.toString()))
                permissions << p.toString();
    QList<QVariantMap> rows;
    for (const QString& p : permissions) {
        QVariantMap row{{"permission", p}, {"permissionText", permissionText(p)}};
        for (int i = 0; i < m_roles.size() && i < 8; ++i)
            row[QStringLiteral("r%1").arg(i)] =
                m_roles.at(i)["permissions"].toArray().contains(QJsonValue(p)) ? QStringLiteral("✓")
                                                                              : QStringLiteral("–");
        rows << row;
    }
    m_matrix.setRows(rows);
    if (m_currentRoleId.isEmpty() && !m_roles.isEmpty())
        m_currentRoleId = m_roles.first()["id"].toString();
    emit listsChanged();
    emit currentChanged();
}

QVariantList UsersViewModel::matrixColumns() const {
    QVariantList cols{QVariantMap{{"role", "permissionText"}, {"title", tr("Permission")}, {"width", 220}}};
    for (int i = 0; i < m_roles.size() && i < 8; ++i)
        cols << QVariantMap{{"role", QStringLiteral("r%1").arg(i)},
                            {"title", m_roles.at(i)["name"].toString()}, {"width", 100}};
    return cols;
}

QVariantList UsersViewModel::roleOptions() const {
    QVariantList out;
    for (const QJsonValue& r : m_roles)
        out << QVariantMap{{"value", r["id"].toString()}, {"text", r["name"].toString()}};
    if (out.isEmpty())
        for (const QString& id : kRoleOrder)
            out << QVariantMap{{"value", id}, {"text", titleCase(id)}};
    return out;
}

QString UsersViewModel::permissionText(const QString& p) {
    static const QHash<QString, const char*> texts{
        {"live.view", QT_TRANSLATE_NOOP("UsersViewModel", "Watch live")},
        {"cameras.read", QT_TRANSLATE_NOOP("UsersViewModel", "See cameras")},
        {"recordings.read", QT_TRANSLATE_NOOP("UsersViewModel", "Play back recordings")},
        {"recordings.export", QT_TRANSLATE_NOOP("UsersViewModel", "Export footage")},
        {"events.read", QT_TRANSLATE_NOOP("UsersViewModel", "See events")},
        {"events.acknowledge", QT_TRANSLATE_NOOP("UsersViewModel", "Acknowledge events")},
        // The app can't move PTZ cameras or talk through them yet; the rows
        // stay so roles show what the backend grants.
        {"ptz.control", QT_TRANSLATE_NOOP("UsersViewModel", "PTZ control (not in this app yet)")},
        {"talk", QT_TRANSLATE_NOOP("UsersViewModel", "Talk through cameras (not in this app yet)")},
        {"layouts.read", QT_TRANSLATE_NOOP("UsersViewModel", "Use shared layouts")},
        {"layouts.write", QT_TRANSLATE_NOOP("UsersViewModel", "Edit shared layouts")},
        {"cameras.write", QT_TRANSLATE_NOOP("UsersViewModel", "Edit cameras")},
        {"pipelines.read", QT_TRANSLATE_NOOP("UsersViewModel", "See pipelines")},
        {"pipelines.write", QT_TRANSLATE_NOOP("UsersViewModel", "Edit pipelines")},
        {"pipelines.run", QT_TRANSLATE_NOOP("UsersViewModel", "Run pipelines")},
        {"sources.read", QT_TRANSLATE_NOOP("UsersViewModel", "See sources")},
        {"sources.write", QT_TRANSLATE_NOOP("UsersViewModel", "Edit sources")},
        {"destinations.read", QT_TRANSLATE_NOOP("UsersViewModel", "See destinations")},
        {"destinations.write", QT_TRANSLATE_NOOP("UsersViewModel", "Edit destinations")},
        {"contacts.read", QT_TRANSLATE_NOOP("UsersViewModel", "See contacts")},
        {"contacts.write", QT_TRANSLATE_NOOP("UsersViewModel", "Edit contacts")},
        {"health.read", QT_TRANSLATE_NOOP("UsersViewModel", "See system health")},
        {"settings.read", QT_TRANSLATE_NOOP("UsersViewModel", "See settings")},
        {"settings.write", QT_TRANSLATE_NOOP("UsersViewModel", "Change settings")},
        {"users.read", QT_TRANSLATE_NOOP("UsersViewModel", "See users")},
        {"users.manage", QT_TRANSLATE_NOOP("UsersViewModel", "Manage users")},
        {"audit.read", QT_TRANSLATE_NOOP("UsersViewModel", "View activity log")},
    };
    const auto it = texts.constFind(p);
    return it == texts.constEnd() ? p : QCoreApplication::translate("UsersViewModel", it.value());
}

// ---------------------------------------------------------------- selection and edits

void UsersViewModel::selectUser(int row) {
    const QString id = row >= 0 && row < m_userRows.rowCount()
                           ? m_userRows.rows().at(row).value("userId").toString()
                           : QString();
    if (id == m_currentId)
        return;
    m_currentId = id;
    loadCurrent();
}

void UsersViewModel::loadCurrent() {
    const QJsonObject u = userById(m_currentId);
    if (u.isEmpty())
        m_currentId.clear();
    m_editRole = u["role"].toString();
    m_editEnabled = u["enabled"].toBool(true);
    emit currentChanged();
}

void UsersViewModel::selectRole(const QString& roleId) {
    m_currentRoleId = roleId;
    emit currentChanged();
}

QString UsersViewModel::currentName() const { return userById(m_currentId)["username"].toString(); }

QString UsersViewModel::currentDetail() const {
    const QJsonObject u = userById(m_currentId);
    if (u.isEmpty())
        return {};
    const QString created = tr("local account, created %1").arg(dateText(u["created_at"].toString()));
    return currentIsMe() ? tr("You, %1").arg(created) : titleCase(created);
}

bool UsersViewModel::currentIsMe() const { return !m_currentId.isEmpty() && m_currentId == m_me; }

void UsersViewModel::setEditRole(const QString& role) {
    if (m_editRole == role)
        return;
    m_editRole = role;
    emit currentChanged();
}

void UsersViewModel::setEditEnabled(bool enabled) {
    if (m_editEnabled == enabled)
        return;
    m_editEnabled = enabled;
    emit currentChanged();
}

bool UsersViewModel::dirty() const {
    const QJsonObject u = userById(m_currentId);
    return !u.isEmpty() && (u["role"].toString() != m_editRole || u["enabled"].toBool(true) != m_editEnabled);
}

QString UsersViewModel::roleDescription() const { return roleById(m_editRole)["description"].toString(); }

QString UsersViewModel::currentRoleName() const { return roleById(m_currentRoleId)["name"].toString(); }

QString UsersViewModel::currentRoleText() const {
    const QJsonObject r = roleById(m_currentRoleId);
    if (r.isEmpty())
        return {};
    int users = 0;
    for (const QJsonValue& u : m_users)
        users += u["role"].toString() == m_currentRoleId ? 1 : 0;
    const QString used = users == 1 ? tr("used by 1 user") : tr("used by %1 users").arg(users);
    return (r["built_in"].toBool() ? tr("Built in, can't be changed") : tr("Custom")) + QStringLiteral(" · ") + used +
           QStringLiteral("\n") + r["description"].toString();
}

QStringList UsersViewModel::currentRolePermissions() const {
    QStringList out;
    for (const QJsonValue& p : roleById(m_currentRoleId)["permissions"].toArray())
        out << permissionText(p.toString());
    return out;
}

void UsersViewModel::revert() { loadCurrent(); }

void UsersViewModel::save() {
    BackendClient* c = client();
    const QJsonObject u = userById(m_currentId);
    if (!c || u.isEmpty() || !dirty())
        return;
    QJsonObject body;
    if (u["role"].toString() != m_editRole)
        body["role"] = m_editRole;
    if (u["enabled"].toBool(true) != m_editEnabled)
        body["enabled"] = m_editEnabled;
    c->patch("/users/" + m_currentId, QJsonDocument(body), this, [this](QRestReply& reply) {
        if (!reply.isSuccess()) {
            emit toast(ApiError::fromReply(reply).text());
            loadCurrent();
            return;
        }
        emit toast(tr("%1 saved.").arg(currentName()));
        reload();
    });
}

// ---------------------------------------------------------------- dialogs

void UsersViewModel::setDialog(const QString& dialog) {
    if (m_dialog == dialog)
        return;
    m_dialog = dialog;
    m_dialogError.clear();
    emit dialogChanged();
}

QString UsersViewModel::deleteQuestion() const {
    return tr("Delete %1? They can't sign in to this site any more. Their entries in the activity log stay.")
        .arg(currentName());
}

void UsersViewModel::add() {
    if (!canManage())
        return;
    if (section() != QLatin1String("roles")) {
        setDialog(QStringLiteral("add"));
        return;
    }
    // Custom roles: the server says whether it offers them.
    BackendClient* c = client();
    const QJsonObject body{{"name", tr("New role")}, {"description", QString()},
                           {"permissions", QJsonArray{"live.view"}}};
    c->post(QStringLiteral("/roles"), QJsonDocument(body), this, [this](QRestReply& reply) {
        if (!reply.isSuccess()) {
            showNotice(ApiError::fromReply(reply));
            return;
        }
        reload();
    });
}

void UsersViewModel::finishDialog(bool ok, const QString& error, const QString& toastText) {
    m_busy = false;
    if (ok) {
        m_dialog.clear();
        m_dialogError.clear();
        emit toast(toastText);
    } else {
        m_dialogError = error;
    }
    emit dialogChanged();
}

void UsersViewModel::createUser(const QString& username, const QString& password, const QString& again,
                                const QString& role) {
    QString error;
    if (username.trimmed().isEmpty())
        error = tr("Enter a username.");
    else if (password.size() < 8)
        error = tr("The password needs at least 8 characters.");
    else if (password != again)
        error = tr("The passwords don't match.");
    BackendClient* c = client();
    if (!error.isEmpty() || !c) {
        m_dialogError = error;
        emit dialogChanged();
        return;
    }
    m_busy = true;
    emit dialogChanged();
    const QJsonObject body{{"username", username.trimmed()}, {"password", password}, {"role", role}};
    const QString name = username.trimmed();
    c->post(QStringLiteral("/users"), QJsonDocument(body), this, [this, name](QRestReply& reply) {
        const bool ok = reply.isSuccess();
        if (ok)
            m_currentId = QJsonDocument::fromJson(reply.readBody())["id"].toString();
        finishDialog(ok, ok ? QString() : ApiError::fromReply(reply).text(), tr("%1 added.").arg(name));
        if (ok)
            reload();
    });
}

void UsersViewModel::setPassword(const QString& password, const QString& again) {
    QString error;
    if (password.size() < 8)
        error = tr("The password needs at least 8 characters.");
    else if (password != again)
        error = tr("The passwords don't match.");
    BackendClient* c = client();
    if (!error.isEmpty() || !c || m_currentId.isEmpty()) {
        m_dialogError = error;
        emit dialogChanged();
        return;
    }
    m_busy = true;
    emit dialogChanged();
    c->patch("/users/" + m_currentId, QJsonDocument(QJsonObject{{"password", password}}), this,
             [this](QRestReply& reply) {
                 const bool ok = reply.isSuccess();
                 finishDialog(ok, ok ? QString() : ApiError::fromReply(reply).text(),
                              tr("New password set for %1.").arg(currentName()));
             });
}

void UsersViewModel::confirmDelete() {
    BackendClient* c = client();
    if (!c || m_currentId.isEmpty())
        return;
    m_busy = true;
    emit dialogChanged();
    const QString name = currentName();
    c->del("/users/" + m_currentId, this, [this, name](QRestReply& reply) {
        const bool ok = reply.isSuccess();
        finishDialog(ok, ok ? QString() : ApiError::fromReply(reply).text(), tr("%1 deleted.").arg(name));
        if (ok) {
            m_currentId.clear();
            reload();
        }
    });
}

void UsersViewModel::showNotice(const ApiError& error) {
    m_noticeText = error.text();
    m_noticePro = error.isProRequired();
    m_learnMoreUrl = error.learnMoreUrl;
    emit noticeChanged();
}

void UsersViewModel::learnMore() {
    if (!m_learnMoreUrl.isEmpty())
        QDesktopServices::openUrl(QUrl(m_learnMoreUrl));
}

void UsersViewModel::dismissNotice() {
    m_noticeText.clear();
    m_noticePro = false;
    m_learnMoreUrl.clear();
    emit noticeChanged();
}

void UsersViewModel::onCommand(const QString& id) {
    if (!active())
        return;
    if (id == QLatin1String("item.add"))
        add();
    else if (id == QLatin1String("list.filter"))
        emit filterFocusRequested();
    else if (id == QLatin1String("item.delete") && canManage() && !m_currentId.isEmpty() && !currentIsMe() &&
             section() == QLatin1String("users"))
        setDialog(QStringLiteral("delete"));
}
